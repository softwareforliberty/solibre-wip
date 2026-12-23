"""Compile one source into the store: its key, its entry and its notes."""

from __future__ import annotations

import hashlib
import os
import subprocess
import sys
import time
from collections.abc import Sequence
from dataclasses import dataclass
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
# A lazy compile's claim, beside its key file: the digest of all its key
# covers but the preprocessed text, the time its preprocessing began, in
# nanoseconds, and the key. The real compile of the same build takes the key
# without preprocessing again while the digest matches and no file the
# preprocessing read, nor any the command names, has changed since that
# time, as make itself judges a target by times (waste-hunt 29).
CLAIM_SUFFIX = ".claim"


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
    store: Path, key: str, command: Sequence[str], wrap: Sequence[str]
) -> int:
    """Compile in a stage of its own and publish the object it makes."""
    compiler, args = command[0], command[1:]
    with entries.staged(store, "compile") as stage:
        print(" ".join(command), flush=True)
        output = stage / f"{key}.o"
        done = subprocess.run(  # noqa: S603 - the compiler is the caller's own
            [*wrap, compiler, *without_outputs(args), "-o", str(output)], check=False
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


def _command_digest(compiler: str, args: Sequence[str], key_text: Sequence[str]) -> str:
    """Return the digest of what a unit's key covers but its preprocessed text.

    The preprocessor's own variables are in it too, as they decide what the
    preprocessing read.
    """
    digest = hashlib.sha256()
    parts = [str(Path.cwd()), tool_identity(compiler), *without_outputs(args)]
    parts += [
        f"{name}={os.environ.get(name, '')}" for name in unit_records.PREPROCESSOR_ENV
    ]
    for part in parts:
        digest.update(part.encode() + b"\0")
    for path in _config_files(args):
        digest.update(_read_config(path) + b"\0")
    for text in key_text:
        digest.update(b"key-text\0" + text.encode() + b"\0")
    return digest.hexdigest()


def _claim_of(unit: Path) -> Path:
    return unit.with_suffix(CLAIM_SUFFIX)


def _dep_files(deps: Path) -> list[Path] | None:
    """Return the files a header list names, or None when it cannot say."""
    try:
        text = deps.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError):
        return None
    rule = text.replace("\\\n", " ").split("\n", 1)[0]
    _target, colon, rest = rule.partition(": ")
    if not colon or "\\" in rest:
        return None
    return [Path(word) for word in rest.split()]


def _unchanged_since(paths: list[Path], began: int) -> bool:
    for path in paths:
        try:
            if path.stat().st_mtime_ns >= began:
                return False
        except OSError:
            return False
    return True


def _read_claim(unit: Path) -> tuple[str, int, str] | None:
    """Return a lazy claim's digest, start and key, when it has them whole."""
    try:
        digest, began, key = _claim_of(unit).read_text(encoding="utf-8").split()
        return digest, int(began), key
    except (OSError, UnicodeDecodeError, ValueError):
        return None


def _inputs_of(deps: Path, args: Sequence[str]) -> list[Path] | None:
    """Return the files a compile read, or None when its header list cannot say.

    They are the header list's, the files its command names and their config
    files.
    """
    read = _dep_files(deps)
    if read is None:
        return None
    named = [Path(arg) for arg in without_outputs(args) if not arg.startswith("-")]
    return [*read, *(path for path in named if path.is_file()), *_config_files(args)]


def _claimed_key(
    unit: Path, deps: Path, compiler: str, args: Sequence[str], key_text: Sequence[str]
) -> str | None:
    """Return the key a lazy compile claimed for the unit, if it still holds."""
    claim = _read_claim(unit)
    if claim is None or not is_lazy(unit):
        return None
    digest, began, key = claim
    inputs = _inputs_of(deps, args)
    holds = (
        unit.read_text(encoding="utf-8").strip() == key
        and digest == _command_digest(compiler, args, key_text)
        and inputs is not None
        and _unchanged_since(inputs, began)
    )
    return key if holds else None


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


def _ensure_object(
    store: Path, key: str, command: Sequence[str], wrap: Sequence[str]
) -> int:
    """Compile the unit into the store unless it has the object; mark it used."""
    if entries.find(store, OBJECTS, key) is None:
        with entries.locked(store, f"compile-{key}"):
            if entries.find(store, OBJECTS, key) is None:
                status = _compile_into_stage(store, key, command, wrap)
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
    wrap: Sequence[str],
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
    status = _ensure_object(store, key, command, wrap)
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


def _key_by_preprocessing(
    store: Path,
    unit: Path,
    deps: Path,
    command: Sequence[str],
    key_text: Sequence[str],
    *,
    lazy: bool,
) -> str | int:
    """Preprocess a unit for its key; a lazy compile of a missing object ends.

    Returns:
        The key; or the status the compile ends with: the preprocessor's
        when it failed, 0 when a lazy compile left a missing object, its
        key file and its claim written.
    """
    compiler, args = command[0], command[1:]
    began = time.time_ns()
    preprocessed = _preprocess(compiler, args, unit, deps)
    if preprocessed.returncode != 0:
        return preprocessed.returncode
    key = _unit_key(compiler, args, key_text, preprocessed.stdout)
    if lazy and entries.find(store, OBJECTS, key) is None:
        _publish_unit(unit, key, store, lazy=True)
        digest = _command_digest(compiler, args, key_text)
        entries.write_file(_claim_of(unit), f"{digest} {began} {key}\n")
        return 0
    return key


@dataclass(frozen=True)
class CompileOptions:
    """How one compile runs, besides its unit and command.

    Attributes:
        key_text: Further text the object's key covers, such as what
            decides how a compiler plugin works.
        image: The id of the image the compile runs in, for record mode.
        root: The checkout's root, for record mode.
        lazy: Whether to leave a missing object unbuilt.
        wrap: A command the compile runs under, such as one that waits for
            a job slot (W93). Neither the key nor the preprocessing runs
            under it, and the key does not cover it.
    """

    key_text: Sequence[str] = ()
    image: str | None = None
    root: Path | None = None
    lazy: bool = False
    wrap: Sequence[str] = ()


def compile_unit(
    store: Path,
    unit: Path,
    deps: Path,
    command: Sequence[str],
    options: CompileOptions = CompileOptions(),  # noqa: B008 - frozen, shared safely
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
        options: The key text, record mode, laziness and wrapper.

    Returns:
        0 on success, else the status of the compiler that failed.

    Raises:
        StoreError: If the command is empty, the unit's name is wrong,
            only one of the image and the root is given, or a lazy compile
            is in record mode.
        CommandNotFoundError: If the compiler cannot be run.
    """
    image, root, key_text = options.image, options.root, options.key_text
    _check_compile_options(unit, command, image, root, lazy=options.lazy)
    if image is not None and root is not None:
        return _compile_recorded(
            store, unit, deps, command, key_text, image, root, options.wrap
        )
    compiler, args = command[0], command[1:]
    key = None
    if not options.lazy:
        key = _claimed_key(unit, deps, compiler, args, key_text)
    _claim_of(unit).unlink(missing_ok=True)
    if key is None:
        found = _key_by_preprocessing(
            store, unit, deps, command, key_text, lazy=options.lazy
        )
        if isinstance(found, int):
            return found
        key = found
    status = _ensure_object(store, key, command, options.wrap)
    if status != 0:
        return status
    _publish_unit(unit, key, store)
    return 0
