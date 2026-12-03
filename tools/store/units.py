"""Compile one source into the store: its key, its entry and its notes."""

from __future__ import annotations

import os
import subprocess
from collections.abc import Sequence
from pathlib import Path

from tools.store import entries
from tools.store.errors import CommandNotFoundError, StoreError
from tools.store.identity import tool_identity
from tools.store.key import object_key

OBJECTS = "objects"
KEY_SUFFIX = ".key"

# Arguments that name an output or ask for a header list, whose value is the
# next argument; the store gives each of them again, in its own places.
_OUTPUT_FLAGS = frozenset({"-o", "-MF", "-MT", "-MQ"})
_OUTPUT_PREFIXES = ("-o", "-MF", "-MT", "-MQ")
_DEPENDENCY_FLAGS = frozenset({"-MD", "-MMD", "-MP", "-MG"})


def without_outputs(args: Sequence[str]) -> list[str]:
    """Drop the arguments that name an output or a header list.

    Args:
        args: A compiler's arguments.

    Returns:
        The other arguments, in order.
    """
    kept: list[str] = []
    skip_next = False
    for arg in args:
        if skip_next:
            skip_next = False
        elif arg in _OUTPUT_FLAGS:
            skip_next = True
        elif arg in _DEPENDENCY_FLAGS or arg.startswith(_OUTPUT_PREFIXES):
            continue
        else:
            kept.append(arg)
    return kept


def _config_files(args: Sequence[str]) -> list[Path]:
    files: list[Path] = []
    for index, arg in enumerate(args):
        if arg == "--config" and index + 1 < len(args):
            files.append(Path(args[index + 1]))
        elif arg.startswith("--config="):
            files.append(Path(arg.removeprefix("--config=")))
    return files


def _read_config(path: Path) -> bytes:
    try:
        return path.read_bytes()
    except OSError as err:
        raise StoreError(f"cannot read {path}") from err


def _run(command: Sequence[str]) -> subprocess.CompletedProcess[bytes]:
    try:
        return subprocess.run(  # noqa: S603 - the compiler is the caller's own
            command, stdout=subprocess.PIPE, check=False
        )
    except FileNotFoundError as err:
        raise CommandNotFoundError(f"cannot run {command[0]}") from err


def _preprocess(
    compiler: str, args: Sequence[str], unit: Path, deps: Path
) -> subprocess.CompletedProcess[bytes]:
    """Preprocess a source, leaving its header list in ``deps``."""
    partial = deps.with_name(f".{deps.name}.{os.getpid()}")
    deps.parent.mkdir(parents=True, exist_ok=True)
    command = [compiler, *without_outputs(args), "-E"]
    command += ["-MMD", "-MP", "-MF", str(partial), "-MT", str(unit)]
    done = _run(command)
    if done.returncode == 0:
        partial.replace(deps)
    return done


def _compile_into_stage(
    store: Path, key: str, compiler: str, args: Sequence[str], command: Sequence[str]
) -> int:
    """Compile in a stage of its own and publish the object it makes."""
    with entries.staged(store, "compile") as stage:
        print(" ".join(command), flush=True)
        output = stage / f"{key}.o"
        done = subprocess.run(  # noqa: S603 - the compiler is the caller's own
            [compiler, *without_outputs(args), "-o", str(output)], check=False
        )
        if done.returncode == 0:
            entries.publish(store, OBJECTS, key, stage)
        return done.returncode


def object_files(store: Path, units: Sequence[Path]) -> list[Path]:
    """Return the object file each unit's key file stands for.

    Args:
        store: The store's folder.
        units: The units' key files.

    Returns:
        The object files in the store, in the order of the key files.

    Raises:
        StoreError: If a key file cannot be read or names no object.
    """
    files: list[Path] = []
    for unit in units:
        try:
            key = unit.read_text(encoding="utf-8").strip()
        except OSError as err:
            raise StoreError(f"cannot read {unit}") from err
        found = entries.find(store, OBJECTS, key)
        if found is None:
            raise StoreError(f"{unit} names no object in the store")
        files.append(found / f"{key}.o")
    return files


def compile_unit(
    store: Path,
    unit: Path,
    deps: Path,
    command: Sequence[str],
    *,
    key_text: Sequence[str] = (),
) -> int:
    """Compile a source unless the store already has its object.

    Args:
        store: The store's folder.
        unit: The unit's key file, ending in ``.key``.
        deps: Where the header list goes.
        command: The compiler and its arguments, as make would run them.
        key_text: Further text the object's key covers, such as what decides
            how a compiler plugin works.

    Returns:
        0 on success, else the status of the compiler that failed.

    Raises:
        StoreError: If the command is empty or the unit's name is wrong.
        CommandNotFoundError: If the compiler cannot be run.
    """
    if not command or not unit.name.endswith(KEY_SUFFIX):
        raise StoreError("usage: compile --unit <file>.key --deps <file> -- <command>")
    compiler, args = command[0], command[1:]
    preprocessed = _preprocess(compiler, args, unit, deps)
    if preprocessed.returncode != 0:
        return preprocessed.returncode
    key = object_key(
        preprocessed=preprocessed.stdout,
        args=args,
        configs=[
            *(_read_config(path) for path in _config_files(args)),
            *(text.encode() for text in key_text),
        ],
        cwd=str(Path.cwd()),
        compiler=tool_identity(compiler),
    )
    if entries.find(store, OBJECTS, key) is None:
        with entries.locked(store, f"compile-{key}"):
            if entries.find(store, OBJECTS, key) is None:
                status = _compile_into_stage(store, key, compiler, args, command)
                if status != 0:
                    return status
    entries.use(store, key)
    entry = entries.entry_path(store, OBJECTS, key)
    entries.write_file(unit, f"{key}\n")
    fragment = unit.with_name(unit.name.removesuffix(KEY_SUFFIX) + ".entry.d")
    entries.write_file(fragment, f"{unit}: {entry}\n")
    return 0
