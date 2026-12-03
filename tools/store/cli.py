"""The store's command line: python -m tools.store --store <dir> <command>."""

from __future__ import annotations

import sys
from collections.abc import Callable, Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.store import entries
from tools.store.errors import CommandNotFoundError, StoreError
from tools.store.programs import link_notes, link_program
from tools.store.units import compile_unit

_USAGE = "usage: --store <dir> <command>"
_LOCK_USAGE = "usage: lock <name> -- <command>"
_LINK_USAGE = (
    "usage: link --program <file>.key --exe <file> [--archive]"
    " [--key-text <text>]... -- <command>"
)
_NOTES_USAGE = "usage: notes --program <file>.key --into <folder>"
_COMPILE_USAGE = (
    "usage: compile --unit <file>.key --deps <file> [--key-text <text>]... -- <command>"
)


@dataclass(frozen=True)
class Parsed:
    """A command's options, switches and the command after ``--``."""

    options: dict[str, list[str]]
    switches: frozenset[str]
    command: list[str]

    def one(self, name: str, usage: str) -> Path:
        """Return the single value of a required option as a path."""
        values = self.options.get(name, [])
        if len(values) != 1 or not self.command:
            raise StoreError(usage)
        return Path(values[0])

    def all(self, name: str) -> list[str]:
        """Return every value of an option that may repeat."""
        return self.options.get(name, [])


def _parse(args: Sequence[str], switches: frozenset[str] = frozenset()) -> Parsed:
    """Split ``--name value`` options and switches from the command."""
    if "--" not in args:
        raise StoreError("missing -- before the command")
    index = list(args).index("--")
    options: dict[str, list[str]] = {}
    found: set[str] = set()
    words = iter(args[:index])
    for word in words:
        if word in switches:
            found.add(word)
            continue
        value = next(words, None)
        if value is None:
            raise StoreError(f"option {word} has no value")
        options.setdefault(word, []).append(value)
    return Parsed(options, frozenset(found), list(args[index + 1 :]))


def _passing_not_found(work: Callable[[], int]) -> int:
    """Run a command, turning a missing compiler into status 127."""
    try:
        return work()
    except CommandNotFoundError as err:
        print(f"store: {err}", file=sys.stderr)
        return entries.COMMAND_NOT_FOUND


def _lock(store: Path, args: Sequence[str]) -> int:
    if len(args) < 3 or args[1] != "--":
        raise StoreError(_LOCK_USAGE)
    return _passing_not_found(lambda: entries.lock(store, args[0], args[2:]))


def _compile(store: Path, args: Sequence[str]) -> int:
    parsed = _parse(args)
    unit = parsed.one("--unit", _COMPILE_USAGE)
    deps = parsed.one("--deps", _COMPILE_USAGE)
    return _passing_not_found(
        lambda: compile_unit(
            store, unit, deps, parsed.command, key_text=parsed.all("--key-text")
        )
    )


def _link(store: Path, args: Sequence[str]) -> int:
    parsed = _parse(args, frozenset({"--archive"}))
    program = parsed.one("--program", _LINK_USAGE)
    exe = parsed.one("--exe", _LINK_USAGE)
    return _passing_not_found(
        lambda: link_program(
            store,
            program,
            exe,
            parsed.command,
            archive="--archive" in parsed.switches,
            key_text=parsed.all("--key-text"),
        )
    )


def _notes(store: Path, args: Sequence[str]) -> int:
    options = dict(zip(args[::2], args[1::2], strict=False))
    if len(args) != 4 or set(options) != {"--program", "--into"}:
        raise StoreError(_NOTES_USAGE)
    link_notes(store, Path(options["--program"]), Path(options["--into"]))
    return 0


def _run(store: Path, command: str, args: Sequence[str]) -> int:
    if command == "lock":
        return _lock(store, args)
    if command == "compile":
        return _compile(store, args)
    if command == "link":
        return _link(store, args)
    if command == "notes":
        return _notes(store, args)
    raise StoreError(f"unknown command '{command}'")


def main(argv: Sequence[str]) -> int:
    """Run one command of the store.

    Returns:
        The command's status, which a failed command passes through, or 2
        for a usage error, after printing ``store: <message>``.
    """
    try:
        if len(argv) < 3 or argv[0] != "--store":
            raise StoreError(_USAGE)
        return _run(Path(argv[1]), argv[2], argv[3:])
    except StoreError as err:
        print(f"store: {err}", file=sys.stderr)
        return 2
