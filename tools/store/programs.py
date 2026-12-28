"""Link programs, libraries and archives of stored objects into the store."""

from __future__ import annotations

import subprocess
from collections.abc import Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.store import entries
from tools.store.errors import StoreError
from tools.store.identity import file_digest, tool_identity
from tools.store.key import key_args, program_key, without_outputs
from tools.store.units import KEY_SUFFIX, OBJECTS, is_lazy, write_key_file

PROGRAMS = "programs"
PROGRAM_FILE = "program"
OBJECTS_FILE = "objects"
_LD_PATH = "--ld-path="


@dataclass(frozen=True)
class Inputs:
    """What a link reads: the stored objects and libraries, and the rest."""

    objects: list[str]
    libraries: list[str]
    arguments: list[str]
    command: list[str]
    program_entries: list[str]


@dataclass(frozen=True)
class LinkKey:
    """The key of a link, and the program entries its key files name.

    Attributes:
        key: The key the program is stored under.
        libraries: The keys of the program entries that key files in the
            command stand for, in order.
    """

    key: str
    libraries: list[str]


def _key_of(key_file: Path) -> str:
    try:
        return key_file.read_text(encoding="utf-8").strip()
    except OSError as err:
        raise StoreError(f"cannot read {key_file}") from err


def _resolve(
    store: Path,
    args: Sequence[str],
    object_keys: Mapping[Path, str],
    *,
    lazy: bool = False,
) -> Inputs:
    """Replace each key file in the arguments by what it stands for.

    A key file in ``object_keys`` stands for its key there, whether or not
    the file exists yet; any other is read. With ``lazy``, a key file a lazy
    compile wrote stands for its object though the store lacks it, as a
    real link would once the object is built; its command word is then the
    object's path to be.
    """
    objects: list[str] = []
    libraries: list[str] = []
    arguments: list[str] = []
    command: list[str] = []
    program_entries: list[str] = []
    for arg in args:
        if arg.endswith(KEY_SUFFIX):
            key = object_keys.get(Path(arg)) or _key_of(Path(arg))
            found = entries.find(store, OBJECTS, key)
            if found is not None:
                objects.append(key)
                command.append(str(found / f"{key}.o"))
                continue
            found = entries.find(store, PROGRAMS, key)
            if found is None and lazy and is_lazy(Path(arg)):
                objects.append(key)
                command.append(str(entries.entry_path(store, OBJECTS, key)))
                continue
            if found is None:
                raise StoreError(_gone(Path(arg), object_keys))
            libraries.append(key)
            program_entries.append(key)
            command.append(str(found / PROGRAM_FILE))
            continue
        if Path(arg).is_file():
            libraries.append(_file_digest(Path(arg)))
        arguments.append(arg)
        command.append(arg)
    libraries.extend(_searched_libraries(args))
    return Inputs(objects, libraries, arguments, command, program_entries)


def _gone(key_file: Path, object_keys: Mapping[Path, str]) -> str:
    """Say a key file names no entry, removing the file when it was read.

    Such a file outlived its entry, as when a checkout on older code trimmed
    the store, and make takes it as built; without it, make builds the entry
    again on its next run (shared-store R35).
    """
    message = f"{key_file} names no entry in the store"
    if key_file in object_keys:
        return message
    key_file.unlink(missing_ok=True)
    return f"{message}; removed it: run make again"


def _file_digest(path: Path) -> str:
    """Digest a file's bytes, as the step's other links already may have."""
    return file_digest(path)


def _search_folders(args: Sequence[str]) -> list[Path]:
    """List the folders the ``-L`` arguments name, in order."""
    folders: list[Path] = []
    for index, arg in enumerate(args):
        if arg == "-L" and index + 1 < len(args):
            folders.append(Path(args[index + 1]))
        elif arg.startswith("-L"):
            folders.append(Path(arg[2:]))
    return folders


def _find_library(name: str, folders: Sequence[Path]) -> Path | None:
    """Find lib<name>.so, else lib<name>.a, in the first folder that has one."""
    for folder in folders:
        for candidate in (f"lib{name}.so", f"lib{name}.a"):
            if (folder / candidate).is_file():
                return folder / candidate
    return None


def _searched_libraries(args: Sequence[str]) -> list[str]:
    """Digest the library each ``-l`` names in the ``-L`` folders, if found."""
    folders = _search_folders(args)
    found = (
        _find_library(arg[2:], folders)
        for arg in args
        if arg.startswith("-l") and arg != "-l"
    )
    return [_file_digest(path) for path in found if path is not None]


def _linker_identity(args: Sequence[str]) -> str:
    for arg in args:
        if arg.startswith(_LD_PATH):
            return tool_identity(arg.removeprefix(_LD_PATH))
    return ""


def _program_key(
    store: Path,
    command: Sequence[str],
    archive: bool,
    key_text: Sequence[str],
    object_keys: Mapping[Path, str],
    *,
    lazy: bool = False,
) -> tuple[str, Inputs]:
    """Return the key a link is stored under, with what it resolved."""
    tool, args = command[0], command[1:]
    inputs = _resolve(store, without_outputs(args), object_keys, lazy=lazy)
    identity = tool_identity(tool)
    key = program_key(
        objects=inputs.objects,
        args=[
            *key_args(inputs.arguments),
            *(f"--key-text={text}" for text in key_text),
        ],
        libraries=inputs.libraries,
        compiler="" if archive else identity,
        linker=identity if archive else _linker_identity(args),
    )
    return key, inputs


def link_key(
    store: Path,
    command: Sequence[str],
    object_keys: Mapping[Path, str],
    *,
    archive: bool = False,
    key_text: Sequence[str] = (),
) -> LinkKey:
    """Return the key ``link_program`` stores the link of a command under.

    Both call the same code, so a plan finds exactly the entry a link
    would, before any key file is written.

    Args:
        store: The store's folder.
        command: The linker (or ``ar``) and its arguments, as ``link_program``
            takes them.
        object_keys: The object key each unit's key file will hold, which
            stands in for reading the file.
        archive: Whether the command makes an archive.
        key_text: Further text the program's key covers.

    Returns:
        The key, and the keys of the program entries that key files name.

    Raises:
        StoreError: If the command is empty or a key file names no entry.
    """
    if not command:
        raise StoreError("usage: link --program <file>.key --exe <file> -- <command>")
    key, inputs = _program_key(store, command, archive, key_text, object_keys)
    return LinkKey(key, inputs.program_entries)


def mark_used(store: Path, program_key: str) -> None:
    """Mark a program entry and the objects it was linked from as used.

    Args:
        store: The store's folder.
        program_key: The program entry's key.
    """
    entries.use(store, program_key)
    listing = entries.entry_path(store, PROGRAMS, program_key) / OBJECTS_FILE
    if listing.is_file():
        for object_key in listing.read_text(encoding="utf-8").split():
            entries.use(store, object_key)


def _link_into_stage(
    store: Path, key: str, tool: str, archive: bool, inputs: Inputs
) -> int:
    """Link in a stage of its own and publish the program it makes."""
    with entries.staged(store, "link") as stage:
        output = stage / PROGRAM_FILE
        command = without_outputs(inputs.command)
        if archive:
            command = [command[0], str(output), *command[1:]]
        else:
            command = [*command, "-o", str(output)]
        done = subprocess.run(  # noqa: S603 - the tool is the caller's own
            [tool, *command], check=False
        )
        if done.returncode == 0:
            objects = "".join(f"{object_key}\n" for object_key in inputs.objects)
            (stage / OBJECTS_FILE).write_text(objects, encoding="utf-8")
            entries.publish(store, PROGRAMS, key, stage)
        return done.returncode


def link_program(
    store: Path,
    program: Path,
    exe: Path,
    command: Sequence[str],
    *,
    archive: bool,
    key_text: Sequence[str] = (),
    lazy: bool = False,
) -> int:
    """Link stored objects unless the store already has the program.

    A lazy link of a program the store lacks writes the key file, and a
    fragment naming the entry only outside a lazy make, removes the path
    that linked to an older program, and links nothing; its units may be
    key files a lazy compile wrote (lint-test-caches R27).

    Args:
        store: The store's folder.
        program: The program's key file, ending in ``.key``.
        exe: The path that becomes a link to the program's entry.
        command: The linker (or ``ar``) and its arguments, where a key file
            stands for its object or library. With ``archive``, the first
            argument is ``ar``'s operation and the output follows it.
        archive: Whether the command makes an archive.
        key_text: Further text the program's key covers.
        lazy: Whether to leave a missing program unlinked.

    Returns:
        0 on success, else the status of the tool that failed.

    Raises:
        StoreError: If the command is empty, the program's name is wrong or
            a key file names no entry.
    """
    if not command or not program.name.endswith(KEY_SUFFIX):
        raise StoreError("usage: link --program <file>.key --exe <file> -- <command>")
    tool = command[0]
    key, inputs = _program_key(store, command, archive, key_text, {}, lazy=lazy)
    entry = entries.entry_path(store, PROGRAMS, key)
    if lazy and entries.find(store, PROGRAMS, key) is None:
        exe.unlink(missing_ok=True)
        write_key_file(program, key, entry, lazy=True)
        return 0
    if entries.find(store, PROGRAMS, key) is None:
        with entries.locked(store, f"link-{key}"):
            if entries.find(store, PROGRAMS, key) is None:
                print(" ".join(command), flush=True)
                status = _link_into_stage(store, key, tool, archive, inputs)
                if status != 0:
                    return status
    for used in (key, *inputs.objects):
        entries.use(store, used)
    entries.replace_link(exe, entry / PROGRAM_FILE)
    write_key_file(program, key, entry, lazy=False)
    return 0


def link_notes(store: Path, program: Path, folder: Path) -> None:
    """Link each object's coverage notes into a folder, beside its counters.

    Args:
        store: The store's folder.
        program: The program's key file.
        folder: Where the links go, made if it is missing.

    Raises:
        StoreError: If the key file names no program in the store.
    """
    key = _key_of(program)
    found = entries.find(store, PROGRAMS, key)
    if found is None:
        raise StoreError(f"{program} names no program in the store")
    folder.mkdir(parents=True, exist_ok=True)
    for object_key in (found / OBJECTS_FILE).read_text(encoding="utf-8").split():
        notes = entries.entry_path(store, OBJECTS, object_key) / f"{object_key}.gcno"
        if notes.exists():
            entries.replace_link(folder / notes.name, notes)
