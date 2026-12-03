"""The store's command line: python -m tools.store --store <dir> <command>."""

from __future__ import annotations

import sys
from collections.abc import Callable, Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.store import entries
from tools.store.errors import CommandNotFoundError, StoreError
from tools.store.programs import link_notes, link_program
from tools.store.records import (
    pass_key,
    record_file,
    record_pass,
    show,
    text_key,
    todo,
)
from tools.store.units import compile_unit

_USAGE = "usage: --store <dir> <command>"
_LOCK_USAGE = "usage: lock <name> -- <command>"
_LINK_USAGE = (
    "usage: link --program <file>.key --exe <file> [--archive]"
    " [--key-text <text>]... -- <command>"
)
_RECORDS_USAGE = (
    "usage: records todo|pass|file|key ...\n"
    "  todo --data <file> --image <id> <program>.key...\n"
    "  pass <program>.key --data <file> --image <id> [--file <file>]...\n"
    "  pass --key <key> [--file <file>]...\n"
    "  show --data <file> --image <id> --name <file name> <program>.key...\n"
    "  file <key> <name>\n"
    "  key [--text <text>]... [--file <file>]..."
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


def _split(
    args: Sequence[str], names: frozenset[str]
) -> tuple[dict[str, list[str]], list[str]]:
    """Split ``--name value`` options, which must be known, from the rest."""
    options: dict[str, list[str]] = {}
    rest: list[str] = []
    words = iter(args)
    for word in words:
        if not word.startswith("--"):
            rest.append(word)
            continue
        value = next(words, None)
        if word not in names or value is None:
            raise StoreError(_RECORDS_USAGE)
        options.setdefault(word, []).append(value)
    return options, rest


def _one(options: dict[str, list[str]], name: str) -> str:
    values = options.get(name, [])
    if len(values) != 1:
        raise StoreError(_RECORDS_USAGE)
    return values[0]


def _records_todo(store: Path, args: Sequence[str]) -> int:
    options, rest = _split(args, frozenset({"--data", "--image"}))
    data, image = Path(_one(options, "--data")), _one(options, "--image")
    for program in todo(store, [Path(name) for name in rest], data, image):
        print(program)
    return 0


def _records_pass(store: Path, args: Sequence[str]) -> int:
    names = frozenset({"--data", "--image", "--file", "--key"})
    options, rest = _split(args, names)
    files = [Path(name) for name in options.get("--file", [])]
    if "--key" in options:
        if rest or len(options["--key"]) != 1 or "--data" in options:
            raise StoreError(_RECORDS_USAGE)
        record_pass(store, options["--key"][0], files)
        return 0
    if len(rest) != 1:
        raise StoreError(_RECORDS_USAGE)
    data, image = Path(_one(options, "--data")), _one(options, "--image")
    record_pass(store, pass_key(Path(rest[0]), data, image), files)
    return 0


def _records_show(store: Path, args: Sequence[str]) -> int:
    options, rest = _split(args, frozenset({"--data", "--image", "--name"}))
    data, image = Path(_one(options, "--data")), _one(options, "--image")
    name = _one(options, "--name")
    for program, key, found in show(
        store, [Path(path) for path in rest], data, image, name
    ):
        print(program, key, found if found is not None else "-")
    return 0


def _records_file(store: Path, args: Sequence[str]) -> int:
    if len(args) != 2:
        raise StoreError(_RECORDS_USAGE)
    found = record_file(store, args[0], args[1])
    if found is not None:
        print(found)
    return 0


def _records_key(args: Sequence[str]) -> int:
    options, rest = _split(args, frozenset({"--text", "--file"}))
    if rest:
        raise StoreError(_RECORDS_USAGE)
    files = [Path(name) for name in options.get("--file", [])]
    print(text_key(options.get("--text", []), files))
    return 0


def _records(store: Path, args: Sequence[str]) -> int:
    if not args:
        raise StoreError(_RECORDS_USAGE)
    command, rest = args[0], args[1:]
    if command == "todo":
        return _records_todo(store, rest)
    if command == "pass":
        return _records_pass(store, rest)
    if command == "show":
        return _records_show(store, rest)
    if command == "file":
        return _records_file(store, rest)
    if command == "key":
        return _records_key(rest)
    raise StoreError(_RECORDS_USAGE)


def _run(store: Path, command: str, args: Sequence[str]) -> int:
    if command == "lock":
        return _lock(store, args)
    if command == "compile":
        return _compile(store, args)
    if command == "link":
        return _link(store, args)
    if command == "notes":
        return _notes(store, args)
    if command == "records":
        return _records(store, args)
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
