"""Plan and take: which programs a store can hand over, and handing one over."""

from __future__ import annotations

import os
import re
from collections.abc import Iterable, Iterator, Mapping
from dataclasses import dataclass
from itertools import islice
from pathlib import Path

from tools.store import entries, unit_records
from tools.store.errors import StoreError
from tools.store.programs import PROGRAM_FILE, PROGRAMS, link_key, mark_used
from tools.store.unit_records import UnitCommand

_MALFORMED = "malformed build description"
_PROGRAM_KEY = re.compile(r"[0-9a-f]{64}")


@dataclass(frozen=True)
class ProgramBuild:
    """The commands that build one program, as the Makefile prints them.

    Attributes:
        name: The program's name.
        units: Each unit's key file and compile command.
        link_argv: The link command, which names the units' key files.
    """

    name: str
    units: list[UnitCommand]
    link_argv: list[str]


def _words(data: bytes) -> Iterator[str]:
    """Split NUL-terminated words; bytes that aren't UTF-8 are kept as they are."""
    if data and not data.endswith(b"\0"):
        raise StoreError(_MALFORMED)
    text = data.decode("utf-8", "surrogateescape")
    return iter(text.split("\0")[:-1])


def _count(words: Iterator[str]) -> int:
    word = next(words, "")
    if not word.isascii() or not word.isdecimal():
        raise StoreError(_MALFORMED)
    return int(word)


def _argv(words: Iterator[str]) -> list[str]:
    """Read a count and that many words."""
    count = _count(words)
    argv = list(islice(words, count))
    if len(argv) != count or not argv:
        raise StoreError(_MALFORMED)
    return argv


def _name(words: Iterator[str]) -> str:
    """Read the word after ``program``, which must not be empty."""
    name = next(words, "")
    if not name:
        raise StoreError(_MALFORMED)
    return name


def _unit(words: Iterator[str]) -> UnitCommand:
    """Read the key file and the command that follow ``unit``."""
    key_file = next(words, "")
    if not key_file:
        raise StoreError(_MALFORMED)
    return UnitCommand(Path(key_file), tuple(_argv(words)))


def parse_builds(data: bytes) -> list[ProgramBuild]:
    """Read the build descriptions the Makefile prints.

    Each program is the words ``program <name>``, ``unit <key file> <n> <n
    words>`` for each unit, and ``link <n> <n words>``, each word ending in a
    NUL.

    Args:
        data: The descriptions.

    Returns:
        One build for each program, in order.

    Raises:
        StoreError: If the descriptions are malformed.
    """
    words = _words(data)
    builds: list[ProgramBuild] = []
    name: str | None = None
    units: list[UnitCommand] = []
    for word in words:
        if word == "program":
            name = _name(words)
            units = []
        elif word == "unit" and name is not None:
            units.append(_unit(words))
        elif word == "link" and name is not None and units:
            builds.append(ProgramBuild(name, units, _argv(words)))
            name = None
        else:
            raise StoreError(_MALFORMED)
    if name is not None:
        raise StoreError(_MALFORMED)
    return builds


@dataclass(frozen=True)
class ProgramKeys:
    """The key texts of one program's units.

    Attributes:
        own: The program's key text, which its mutated sources' objects
            cover, and every unit's when there is no shared text.
        shared: The text that covers every other unit, which is the same for
            each program built with the same tools (mutation-speed R1), or
            empty.
        mutated: The sources whose objects the program's own text covers.
    """

    own: str
    shared: str = ""
    mutated: frozenset[str] = frozenset()

    def for_unit(self, unit: UnitCommand) -> list[str]:
        """Return the key text the unit's object is covered by, as a list."""
        if self.shared and unit.argv[-1] not in self.mutated:
            return [self.shared]
        return [self.own] if self.own else []


def parse_shared(text: str) -> dict[str, tuple[str, frozenset[str]]]:
    """Read the shared-keys file: a program, its mutated sources, the text.

    Each line is a program, a space, its mutated sources joined by commas, a
    space, and the rest of the line, the shared key text.

    Args:
        text: The file's content.

    Returns:
        Each program's shared key text, which may be empty, and its mutated
        sources.
    """
    shared: dict[str, tuple[str, frozenset[str]]] = {}
    for line in text.splitlines():
        name, _, rest = line.partition(" ")
        sources, _, key_text = rest.partition(" ")
        if name:
            shared[name] = (key_text, frozenset(filter(None, sources.split(","))))
    return shared


def parse_keys(text: str) -> dict[str, str]:
    """Read the keys file: lines of a program, a space and its key text.

    Args:
        text: The file's content.

    Returns:
        Each program's key text, which may be empty.
    """
    keys: dict[str, str] = {}
    for line in text.splitlines():
        name, _, key_text = line.partition(" ")
        if name:
            keys[name] = key_text
    return keys


def _reused_key(
    store: Path,
    root: Path,
    image: str,
    keys: ProgramKeys,
    build: ProgramBuild,
    values: unit_records.Values,
) -> str | None:
    """Return the program's key when everything it needs is in the store."""
    object_keys: dict[Path, str] = {}
    for unit in build.units:
        found = unit_records.find(
            store, unit, root, image, os.environ, keys.for_unit(unit), values
        )
        if found.object_key is None:
            return None
        object_keys[unit.key_file] = found.object_key
    linked = link_key(store, build.link_argv, object_keys)
    if entries.find(store, PROGRAMS, linked.key) is None:
        return None
    for library in linked.libraries:
        entries.use(store, library)
    return linked.key


def plan(
    store: Path,
    root: Path,
    image: str,
    keys: Mapping[str, ProgramKeys],
    builds: Iterable[ProgramBuild],
) -> list[tuple[str, str | None]]:
    """Decide which programs the store can hand over as they were built.

    A program is reused when every unit's record matches the tree and has an
    object, and the program the link would make is in the store. The entries
    read are marked used, and so are the libraries of a reused program. A
    program whose lookup fails is not reused.

    Args:
        store: The store's folder.
        root: The checkout's root.
        image: The id of the image the builds run in.
        keys: Each program's key texts, which its objects' keys cover.
        builds: The programs' build commands.

    Returns:
        Each program's name and the key of its program entry, or ``None``
        when it must be built, in order.
    """
    values = unit_records.Values()
    planned: list[tuple[str, str | None]] = []
    for build in builds:
        program_keys = keys.get(build.name, ProgramKeys(""))
        try:
            key = _reused_key(store, root, image, program_keys, build, values)
        except (StoreError, OSError):
            key = None
        planned.append((build.name, key))
    return planned


def take(store: Path, program_key: str, exe: Path) -> bool:
    """Put a program of the store in place, as a link was made to it.

    The program and its objects are marked used, as a link marks them.

    Args:
        store: The store's folder.
        program_key: The key of the program entry.
        exe: The path that becomes a link to the entry's program, whose
            folders are made if they are missing.

    Returns:
        ``True`` when the program is in place, ``False`` when the key isn't
        a 64-digit key or the store has no such entry, in which case
        nothing is changed.
    """
    if not _PROGRAM_KEY.fullmatch(program_key):
        return False
    entry = entries.find(store, PROGRAMS, program_key)
    if entry is None:
        return False
    entries.replace_link(exe, entry / PROGRAM_FILE)
    mark_used(store, program_key)
    return True
