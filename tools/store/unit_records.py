"""Unit records: what a unit's preprocessing read, and the object it led to.

A unit record finds a unit's object without preprocessing the unit again
(ADR 0012). This module reaches the inputs recorder only through its
library, the one import below.

Two kinds of entry live in the store's ``units`` folder:

- A unit record, keyed on the unit's command and where it runs, holds the
  ``inputs`` the unit's preprocessing read, as gzip of the lines of a
  tab-separated access and path, and their ``digest``. When the digest no
  longer matches, the next record is under the child key of the digest, so no
  entry is ever rewritten (ADR 0006).
- A unit object record, keyed on a unit record and the program's key text,
  holds the key of the object in its ``object`` file.
"""

from __future__ import annotations

import gzip
import hashlib
import re
import tempfile
import zlib
from collections.abc import Callable, Iterable, Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.inputtrace import library
from tools.store import code_view, entries
from tools.store import key as keys
from tools.store.key import (
    unit_object_key,
    unit_record_child_key,
    unit_record_key,
    without_outputs,
)

UNITS = "units"
INPUTS_FILE = "inputs"
DIGEST_FILE = "digest"
OBJECT_FILE = "object"
_OBJECTS = "objects"
_OBJECT_KEY = re.compile(r"[0-9a-f]{64}")

# The variables Clang's driver and preprocessor read, which so decide what
# a unit's preprocessing reads. A record is keyed on each one's value, or
# on its absence.
PREPROCESSOR_ENV = (
    "CPATH",
    "C_INCLUDE_PATH",
    "CPLUS_INCLUDE_PATH",
    "OBJC_INCLUDE_PATH",
    "OBJCPLUS_INCLUDE_PATH",
    "CCC_OVERRIDE_OPTIONS",
    "COMPILER_PATH",
    "SOURCE_DATE_EPOCH",
)

# The recorder's own words for an input, which the records are made of.
Access = library.Access
Input = library.Input
Values = library.Values
UnknownInputs = library.UnknownInputs
CannotReadError = library.CannotReadError

TRACE_SECONDS = 300


def input_lines(found: Iterable[Input], values: Values) -> list[str]:
    """Make the lines of the inputs, each value read once through the cache.

    Args:
        found: The inputs.
        values: The cache the values are read through.

    Returns:
        One tab-separated line of access, path and value for each input,
        sorted.

    Raises:
        library.CannotReadError: If a value can't be read.
    """
    return library.input_lines(found, values)


def _digest(lines: Iterable[str]) -> str:
    text = "".join(f"{line}\n" for line in lines)
    return hashlib.sha256(text.encode("utf-8", "surrogateescape")).hexdigest()


def _publish_files(store: Path, kind_key: str, files: dict[str, bytes]) -> bool:
    """Stage an entry of the given files and publish it, unless the key has one."""
    with entries.staged(store, "unit-record") as stage:
        for name, content in files.items():
            (stage / name).write_bytes(content)
        return entries.publish(store, UNITS, kind_key, stage)


def record(store: Path, at_key: str, inputs: Iterable[Input], values: Values) -> bool:
    """Publish the unit record of a key: what its unit read, and the digest.

    Args:
        store: The store's folder.
        at_key: The key of the record, where its chain ended.
        inputs: What the unit's preprocessing read inside the checkout.
            Their paths are kept as the compiler named them, so a link in
            a folder is resolved again at each walk (R2).
        values: The cache the inputs' values are read through.

    Returns:
        ``True`` when the record is new, ``False`` when the key already had
        one, which stays as it was.

    Raises:
        library.CannotReadError: If a value can't be read.
    """
    found = list(inputs)
    lines = input_lines(found, values)
    named = sorted({(i.path, i.access.value) for i in found})
    paths = "".join(f"{access}\t{path}\n" for path, access in named)
    return _publish_files(
        store,
        at_key,
        {
            INPUTS_FILE: gzip.compress(paths.encode("utf-8", "surrogateescape")),
            DIGEST_FILE: _digest(lines).encode(),
        },
    )


def record_object(
    store: Path, record_key: str, key_text: Sequence[str], object_key: str
) -> bool:
    """Publish the unit object record that names a unit record's object.

    Args:
        store: The store's folder.
        record_key: The key of the unit record that matched or was made.
        key_text: The text the object's key covers beside the source.
        object_key: The key of the object the unit compiled to.

    Returns:
        ``True`` when the record is new, ``False`` when the key already had
        one, which stays as it was.
    """
    return _publish_files(
        store,
        unit_object_key(record_key, key_text),
        {OBJECT_FILE: object_key.encode()},
    )


@dataclass(frozen=True)
class UnitCommand:
    """One unit's compile command, as a build runs it.

    Attributes:
        key_file: The unit's key file, ending in ``.key``.
        argv: The compiler and its arguments.
    """

    key_file: Path
    argv: tuple[str, ...]


@dataclass(frozen=True)
class Found:
    """What a walk of a unit's chain found.

    Attributes:
        record: The key of the record that matched, or ``None``.
        end: The key where the chain ended: the matching record's, or the
            key a new record of the unit goes under.
        object_key: The key of the unit's object when a unit object record
            names one that the store still has, else ``None``.
    """

    record: str | None
    end: str
    object_key: str | None


def root_key(unit: UnitCommand, root: Path, image: str, env: Mapping[str, str]) -> str:
    """Return the key at the start of a unit's chain.

    Args:
        unit: The unit's compile command.
        root: The checkout's root.
        image: The id of the image the compile runs in.
        env: The environment of the compile or the plan.

    Returns:
        The key, which depends on the working folder and on the
        preprocessor's variables in ``env``.
    """
    return unit_record_key(
        args=unit.argv,
        cwd=str(Path.cwd()),
        root=str(root),
        image=image,
        env={name: env.get(name) for name in PREPROCESSOR_ENV},
    )


def _split_lines(text: str) -> list[str]:
    lines = text.split("\n")
    return lines[:-1] if lines[-1] == "" else lines


def _read_record(entry: Path) -> tuple[list[Input], str] | None:
    """Read a record's inputs and digest, or ``None`` when it is unreadable."""
    try:
        packed = (entry / INPUTS_FILE).read_bytes()
        text = gzip.decompress(packed).decode("utf-8", "surrogateescape")
        digest = (entry / DIGEST_FILE).read_text(encoding="utf-8").strip()
    except (OSError, EOFError, zlib.error, ValueError):
        return None
    inputs: list[Input] = []
    for line in _split_lines(text):
        access, tab, path = line.partition("\t")
        try:
            inputs.append(Input(Access(access), path))
        except ValueError:
            return None
        if not tab:
            return None
    return inputs, digest


def _find_object(store: Path, record_key: str, key_text: Sequence[str]) -> str | None:
    """Return the object a unit object record names, if the store has it."""
    key = unit_object_key(record_key, key_text)
    entry = entries.find(store, UNITS, key)
    if entry is None:
        return None
    entries.use(store, key)
    try:
        object_key = (entry / OBJECT_FILE).read_text(encoding="utf-8").strip()
    except (OSError, ValueError):
        return None
    if not _OBJECT_KEY.fullmatch(object_key):
        return None
    if entries.find(store, _OBJECTS, object_key) is None:
        return None
    entries.use(store, object_key)
    return object_key


def find(
    store: Path,
    unit: UnitCommand,
    root: Path,
    image: str,
    env: Mapping[str, str],
    key_text: Sequence[str],
    values: Values,
) -> Found:
    """Walk a unit's chain of records for the one that matches the tree.

    Each record read is marked used. A record that can't be read, or one
    that names a path whose value can't be read, ends the chain as a miss.

    Args:
        store: The store's folder.
        unit: The unit's compile command.
        root: The checkout's root.
        image: The id of the image the compile runs in.
        env: The environment of the compile or the plan.
        key_text: The text the object's key covers beside the source.
        values: The cache the inputs' values are read through.

    Returns:
        Where the chain ended, the matching record and its object, if any.
    """
    matched = _walk(store, root_key(unit, root, image, env), values)
    if matched.record is None:
        return Found(None, matched.end, None)
    object_key = _find_object(store, matched.record, key_text)
    return Found(matched.record, matched.end, object_key)


@dataclass(frozen=True)
class _Walked:
    """Where a walk of a chain ended.

    Attributes:
        record: The key of the record that matches the tree, if any.
        digest: That record's digest.
        end: The key the walk ended at.
        inputs: That record's inputs.
    """

    record: str | None
    digest: str | None
    end: str
    inputs: tuple[Input, ...] = ()


def _walk(store: Path, start: str, values: Values) -> _Walked:
    """Walk a chain from its start key to the record that matches the tree."""
    key = start
    while (entry := entries.find(store, UNITS, key)) is not None:
        entries.use(store, key)
        recorded = _read_record(entry)
        if recorded is None:
            break
        inputs, stored = recorded
        try:
            current = _digest(input_lines(inputs, values))
        except library.CannotReadError:
            break
        if current == stored:
            return _Walked(key, current, key, tuple(inputs))
        key = unit_record_child_key(key, current)
    return _Walked(None, None, key)


def inputs_key(
    store: Path,
    command: Sequence[str],
    root: Path,
    image: str,
    env: Mapping[str, str],
    values: Values,
) -> str:
    """Return the key of a command's inputs: the same when they are the same.

    The key is the hash of the chain's root key and the digest of what the
    command read, never the key of a record, which after a trim can stand
    for another state. When no record matches the tree, the command is
    preprocessed once under the recorder and recorded.

    Args:
        store: The store's folder.
        command: The preprocessing command, compiler first.
        root: The checkout's root.
        image: The id of the image the command runs in.
        env: The environment of the command.
        values: The cache the inputs' values are read through.

    Returns:
        The 64-digit key.

    Raises:
        UnknownInputs: If the command cannot be traced.
        CannotReadError: If a value it read cannot be read.
    """
    start, digest, _ = _matched(store, command, root, image, env, values)
    return keys.inputs_key(start, digest)


def _matched(
    store: Path,
    command: Sequence[str],
    root: Path,
    image: str,
    env: Mapping[str, str],
    values: Values,
) -> tuple[str, str, Sequence[Input]]:
    """Return a command's chain start key, its inputs' digest and its inputs.

    The record that matches the tree gives them; with none, the command is
    preprocessed once under the recorder and recorded.
    """
    start = root_key(UnitCommand(Path("inputs.key"), tuple(command)), root, image, env)
    matched = _walk(store, start, values)
    if matched.digest is not None:
        return start, matched.digest, matched.inputs
    traced = traced_preprocess(command[0], command[1:], root, env)
    record(store, matched.end, traced.inputs, values)
    return start, _digest(input_lines(traced.inputs, values)), traced.inputs


@dataclass(frozen=True)
class InputsKeys:
    """A command's inputs key, its code key, and the lines they are made of.

    Attributes:
        inputs: The key of what the command read, byte for byte.
        code: The same key with each C or C++ file held by its code view
            (code_view), so it stays the same when only comments changed
            (W102).
        lines: The inputs' lines, each a tab-separated access, path and
            value, which say which file changed.
    """

    inputs: str
    code: str
    lines: tuple[str, ...]


def _code_value(values: Values) -> Callable[[Access, str], str]:
    """Return how the code key reads a value: by code view where it has one."""

    def read(access: Access, path: str) -> str:
        if access is Access.CONTENT:
            try:
                found = code_view.code_value(path)
            except OSError as err:
                raise library.CannotReadError(path) from err
            if found is not None:
                return found
        return values.of(access, path)

    return read


def inputs_keys(
    store: Path,
    command: Sequence[str],
    root: Path,
    image: str,
    env: Mapping[str, str],
    values: Values,
) -> InputsKeys:
    """Return a command's inputs key and code key, as inputs_key finds them.

    The arguments and errors are inputs_key's; it returns the keys, and the
    lines of the inputs key. The code key reads every C or C++ file the
    command read, so only a caller that needs it asks: inputs_key doesn't.
    """
    start, digest, found = _matched(store, command, root, image, env, values)
    lines = input_lines(found, values)
    code_lines = input_lines(found, Values(_code_value(values)))
    return InputsKeys(
        inputs=keys.inputs_key(start, digest),
        code=keys.inputs_key(start, _digest(code_lines)),
        lines=tuple(lines),
    )


@dataclass(frozen=True)
class Traced:
    """A unit preprocessed under the recorder.

    Attributes:
        preprocessed: The preprocessed source.
        inputs: What the preprocessing read inside the checkout.
    """

    preprocessed: bytes
    inputs: list[Input]


def traced_preprocess(
    compiler: str, args: Sequence[str], root: Path, env: Mapping[str, str]
) -> Traced:
    """Preprocess a unit under the recorder, and say what it read.

    The preprocessed text goes to a scratch file in a folder of its own in
    the temporary folder, which is removed whatever happens.

    Args:
        compiler: The compiler.
        args: The compiler's arguments.
        root: The checkout's root, which the inputs must lie in.
        env: The environment the compiler runs in.

    Returns:
        The preprocessed source and the inputs.

    Raises:
        UnknownInputs: If the run fails, runs past its limit, or can't be
            traced.
    """
    with tempfile.TemporaryDirectory(prefix="unit-record-") as folder:
        output = Path(folder) / "unit.i"
        command = [compiler, *without_outputs(args), "-E", "-o", str(output)]
        inputs = library.trace_inputs(command, root, env, TRACE_SECONDS)
        try:
            preprocessed = output.read_bytes()
        except OSError as err:
            raise UnknownInputs(f"no preprocessed output: {err}") from err
    return Traced(preprocessed, inputs)
