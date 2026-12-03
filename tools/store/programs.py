"""Link programs, libraries and archives of stored objects into the store."""

from __future__ import annotations

import hashlib
import os
import subprocess
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.store import entries
from tools.store.errors import StoreError
from tools.store.identity import tool_identity
from tools.store.key import key_args, program_key
from tools.store.units import KEY_SUFFIX, OBJECTS, without_outputs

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


def _key_of(key_file: Path) -> str:
    try:
        return key_file.read_text(encoding="utf-8").strip()
    except OSError as err:
        raise StoreError(f"cannot read {key_file}") from err


def _resolve(store: Path, args: Sequence[str]) -> Inputs:
    """Replace each key file in the arguments by what it stands for."""
    objects: list[str] = []
    libraries: list[str] = []
    arguments: list[str] = []
    command: list[str] = []
    for arg in args:
        if arg.endswith(KEY_SUFFIX):
            key = _key_of(Path(arg))
            found = entries.find(store, OBJECTS, key)
            if found is not None:
                objects.append(key)
                command.append(str(found / f"{key}.o"))
                continue
            found = entries.find(store, PROGRAMS, key)
            if found is None:
                raise StoreError(f"{arg} names no entry in the store")
            libraries.append(key)
            command.append(str(found / PROGRAM_FILE))
            continue
        if Path(arg).is_file():
            libraries.append(hashlib.sha256(Path(arg).read_bytes()).hexdigest())
        arguments.append(arg)
        command.append(arg)
    libraries.extend(_searched_libraries(args))
    return Inputs(objects, libraries, arguments, command)


def _searched_libraries(args: Sequence[str]) -> list[str]:
    """Digest the library each ``-l`` names in the ``-L`` folders, if found."""
    folders: list[Path] = []
    digests: list[str] = []
    for index, arg in enumerate(args):
        if arg == "-L" and index + 1 < len(args):
            folders.append(Path(args[index + 1]))
        elif arg.startswith("-L"):
            folders.append(Path(arg[2:]))
    for arg in args:
        if not arg.startswith("-l") or arg == "-l":
            continue
        for folder in folders:
            found = next(
                (
                    folder / name
                    for name in (f"lib{arg[2:]}.so", f"lib{arg[2:]}.a")
                    if (folder / name).is_file()
                ),
                None,
            )
            if found is not None:
                digests.append(hashlib.sha256(found.read_bytes()).hexdigest())
                break
    return digests


def _linker_identity(args: Sequence[str]) -> str:
    for arg in args:
        if arg.startswith(_LD_PATH):
            return tool_identity(arg.removeprefix(_LD_PATH))
    return ""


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
) -> int:
    """Link stored objects unless the store already has the program.

    Args:
        store: The store's folder.
        program: The program's key file, ending in ``.key``.
        exe: The path that becomes a link to the program's entry.
        command: The linker (or ``ar``) and its arguments, where a key file
            stands for its object or library. With ``archive``, the first
            argument is ``ar``'s operation and the output follows it.
        archive: Whether the command makes an archive.
        key_text: Further text the program's key covers.

    Returns:
        0 on success, else the status of the tool that failed.

    Raises:
        StoreError: If the command is empty, the program's name is wrong or
            a key file names no entry.
    """
    if not command or not program.name.endswith(KEY_SUFFIX):
        raise StoreError("usage: link --program <file>.key --exe <file> -- <command>")
    tool, args = command[0], command[1:]
    inputs = _resolve(store, without_outputs(args))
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
    if entries.find(store, PROGRAMS, key) is None:
        with entries.locked(store, f"link-{key}"):
            if entries.find(store, PROGRAMS, key) is None:
                print(" ".join(command), flush=True)
                status = _link_into_stage(store, key, tool, archive, inputs)
                if status != 0:
                    return status
    for used in (key, *inputs.objects):
        entries.use(store, used)
    entry = entries.entry_path(store, PROGRAMS, key)
    _replace_link(exe, entry / PROGRAM_FILE)
    entries.write_file(program, f"{key}\n")
    fragment = program.with_name(program.name.removesuffix(KEY_SUFFIX) + ".entry.d")
    entries.write_file(fragment, f"{program}: {entry}\n")
    return 0


def _replace_link(path: Path, target: Path) -> None:
    """Make ``path`` a link to ``target``, replacing what is there by rename."""
    path.parent.mkdir(parents=True, exist_ok=True)
    partial = path.with_name(f".{path.name}.{os.getpid()}")
    partial.unlink(missing_ok=True)
    partial.symlink_to(target)
    partial.replace(path)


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
            _replace_link(folder / notes.name, notes)
