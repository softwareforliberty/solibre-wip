"""Compile one source into the store: its key, its entry and its notes."""

from __future__ import annotations

import os
import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path

from tools.store import entries, unit_records
from tools.store.errors import CommandNotFoundError, StoreError
from tools.store.identity import tool_identity
from tools.store.key import object_key, without_outputs

OBJECTS = "objects"
KEY_SUFFIX = ".key"
ENTRY_SUFFIX = ".entry.d"
# The make variable a lazy run sets: a lazy key file's fragment names its
# entry only when it is not set, so that run takes the key file as built
# and any other run builds the missing entry (lint-test-caches R27).
LAZY_VARIABLE = "STORE_LAZY"
_LAZY_START = f"ifndef {LAZY_VARIABLE}\n"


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


def _unit_key(
    compiler: str, args: Sequence[str], key_text: Sequence[str], preprocessed: bytes
) -> str:
    """Return the object key of a unit from its preprocessed source."""
    return object_key(
        preprocessed=preprocessed,
        args=args,
        configs=[
            *(_read_config(path) for path in _config_files(args)),
            *(text.encode() for text in key_text),
        ],
        cwd=str(Path.cwd()),
        compiler=tool_identity(compiler),
    )


def _fragment_of(key_file: Path) -> Path:
    return key_file.with_name(key_file.name.removesuffix(KEY_SUFFIX) + ENTRY_SUFFIX)


def write_key_file(key_file: Path, key: str, entry: Path, *, lazy: bool) -> None:
    """Write a key file and the make fragment that names its entry.

    Args:
        key_file: The key file, ending in ``.key``.
        key: The key it holds.
        entry: The entry the key names.
        lazy: Whether the entry may be missing: the fragment then names it
            only for a make that doesn't set ``LAZY_VARIABLE``.
    """
    entries.write_file(key_file, f"{key}\n")
    rule = f"{key_file}: {entry}\n"
    text = f"{_LAZY_START}{rule}endif\n" if lazy else rule
    entries.write_file(_fragment_of(key_file), text)


def is_lazy(key_file: Path) -> bool:
    """Tell whether a lazy compile or link wrote a key file.

    Args:
        key_file: The key file, ending in ``.key``.

    Returns:
        Whether its fragment names its entry only outside a lazy make.
    """
    try:
        with _fragment_of(key_file).open(encoding="utf-8") as fragment:
            return fragment.readline() == _LAZY_START
    except OSError:
        return False


def _publish_unit(unit: Path, key: str, store: Path, *, lazy: bool = False) -> None:
    """Write the unit's key file and the make fragment naming its entry."""
    entry = entries.entry_path(store, OBJECTS, key)
    write_key_file(unit, key, entry, lazy=lazy)


def _ensure_object(store: Path, key: str, command: Sequence[str]) -> int:
    """Compile the unit into the store unless it has the object; mark it used."""
    compiler, args = command[0], command[1:]
    if entries.find(store, OBJECTS, key) is None:
        with entries.locked(store, f"compile-{key}"):
            if entries.find(store, OBJECTS, key) is None:
                status = _compile_into_stage(store, key, compiler, args, command)
                if status != 0:
                    return status
    entries.use(store, key)
    return 0


def _compile_recorded(
    store: Path,
    unit: Path,
    deps: Path,
    command: Sequence[str],
    key_text: Sequence[str],
    image: str,
    root: Path,
) -> int:
    """Compile a unit, finding its object by its records when it has them."""
    compiler, args = command[0], command[1:]
    values = unit_records.Values()
    found = unit_records.find(
        store,
        unit_records.UnitCommand(unit, tuple(command)),
        root,
        image,
        os.environ,
        key_text,
        values,
    )
    if found.object_key is not None:
        _publish_unit(unit, found.object_key, store)
        return 0
    traced = None
    if found.record is None:
        try:
            traced = unit_records.traced_preprocess(compiler, args, root, os.environ)
        except unit_records.UnknownInputs as err:
            print(f"store: no unit record for {unit}: {err.reason}", file=sys.stderr)
    if traced is not None:
        preprocessed = traced.preprocessed
    else:
        done = _preprocess(compiler, args, unit, deps)
        if done.returncode != 0:
            return done.returncode
        preprocessed = done.stdout
    key = _unit_key(compiler, args, key_text, preprocessed)
    status = _ensure_object(store, key, command)
    if status != 0:
        return status
    _publish_unit(unit, key, store)
    if found.record is not None:
        unit_records.record_object(store, found.record, key_text, key)
    elif traced is not None:
        _remember(store, found.end, traced.inputs, key_text, key, values)
    return 0


def _remember(
    store: Path,
    at_key: str,
    inputs: list[unit_records.Input],
    key_text: Sequence[str],
    key: str,
    values: unit_records.Values,
) -> None:
    """Record what a traced unit read, and the object it made.

    A record another writer published first may hold another tree's
    digest, so the object is named only by a record this call made.
    """
    try:
        is_new = unit_records.record(store, at_key, inputs, values)
    except unit_records.CannotReadError:
        return
    if is_new:
        unit_records.record_object(store, at_key, key_text, key)


def _check_compile_options(
    unit: Path,
    command: Sequence[str],
    image: str | None,
    root: Path | None,
    *,
    lazy: bool,
) -> None:
    """Refuse a compile whose options do not go together.

    Args:
        unit: The unit's key file.
        command: The compiler and its arguments.
        image: The image id for record mode, if any.
        root: The checkout's root for record mode, if any.
        lazy: Whether the compile is lazy.

    Raises:
        StoreError: If the command is empty, the unit's name is wrong, only
            one of the image and the root is given, or a lazy compile is in
            record mode.
    """
    if not command or not unit.name.endswith(KEY_SUFFIX):
        raise StoreError("usage: compile --unit <file>.key --deps <file> -- <command>")
    if (image is None) != (root is None):
        raise StoreError("compile takes both --image and --root, or neither")
    if lazy and image is not None:
        raise StoreError("compile takes --lazy or --image, not both")


def compile_unit(
    store: Path,
    unit: Path,
    deps: Path,
    command: Sequence[str],
    *,
    key_text: Sequence[str] = (),
    image: str | None = None,
    root: Path | None = None,
    lazy: bool = False,
) -> int:
    """Compile a source unless the store already has its object.

    With an image and a root the compile is in record mode: it finds the
    object by the unit's records when they match, without preprocessing,
    and otherwise records what the unit read. A lazy compile of an object
    the store lacks writes the key file, and a fragment naming the entry
    only outside a lazy make, and compiles nothing (lint-test-caches R27).

    Args:
        store: The store's folder.
        unit: The unit's key file, ending in ``.key``.
        deps: Where the header list goes.
        command: The compiler and its arguments, as make would run them.
        key_text: Further text the object's key covers, such as what decides
            how a compiler plugin works.
        image: The id of the image the compile runs in, for record mode.
        root: The checkout's root, for record mode.
        lazy: Whether to leave a missing object unbuilt.

    Returns:
        0 on success, else the status of the compiler that failed.

    Raises:
        StoreError: If the command is empty, the unit's name is wrong,
            only one of the image and the root is given, or a lazy compile
            is in record mode.
        CommandNotFoundError: If the compiler cannot be run.
    """
    _check_compile_options(unit, command, image, root, lazy=lazy)
    if image is not None and root is not None:
        return _compile_recorded(store, unit, deps, command, key_text, image, root)
    compiler, args = command[0], command[1:]
    preprocessed = _preprocess(compiler, args, unit, deps)
    if preprocessed.returncode != 0:
        return preprocessed.returncode
    key = _unit_key(compiler, args, key_text, preprocessed.stdout)
    if lazy and entries.find(store, OBJECTS, key) is None:
        _publish_unit(unit, key, store, lazy=True)
        return 0
    status = _ensure_object(store, key, command)
    if status != 0:
        return status
    _publish_unit(unit, key, store)
    return 0
