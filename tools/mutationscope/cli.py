"""The scope tool's command line.

    python -m tools.mutationscope --inputs <file> --obj <prefix>
        --header-lists <folder> --root <checkout> [--every <path>]...
        [--descriptions <base file> <branch file>]

Reads the branch changes on stdin, as NUL-separated pairs of a status
(`A`, `M` or `D`) and a path, and prints the changed programs, one a line.
`--inputs` holds the Makefile's facts about each program, a line each:

    program <name> <test source>
    source <name> <path>
    include <name> <folder>
    generated <file> <input>
    decoded <folder> <input>

`--obj` is the scratch build folder those facts were made in, which becomes
`build/obj`. `--header-lists` is the gate's test folder, whose units' `.d`
files list the headers each included. `--descriptions` holds the build
descriptions under the base's `Makefile` and the branch's, which a `Makefile`
change among the changes is compared by (mutation-scope-narrow R1 to R3).
After the programs, it prints at most one line starting `# `: R2's, or R3's
when that change can't be compared. Exits 0, or 2 on a usage or input error,
with its message on stderr.
"""

from __future__ import annotations

import argparse
import re
import sys
from collections.abc import Callable, Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import BinaryIO

from tools.mutationscope.descriptions import parse
from tools.mutationscope.errors import InputError
from tools.mutationscope.scope import (
    Change,
    ProgramInputs,
    Status,
    changed_programs,
    differing,
)

_ERROR_STATUS = 2
_WORDS_A_LINE = 3
_BUILD_TREE = "build/obj"
_HEADER = re.compile(r"\.(h|hh|hpp|hxx)$")
_KINDS = frozenset({"program", "source", "include", "generated", "decoded"})
_MAKEFILE = "Makefile"
_KIND_MAP = "config/kind-map.txt"
_COULD_NOT_COMPARE = (
    "# could not compare the programs' build descriptions: every program taken up"
)


@dataclass
class _Goal:
    """The facts of the goal's lines."""

    tests: dict[str, str] = field(default_factory=dict)
    sources: dict[str, list[str]] = field(default_factory=dict)
    includes: dict[str, list[str]] = field(default_factory=dict)
    generated: dict[str, list[str]] = field(default_factory=dict)
    decoded: dict[str, list[str]] = field(default_factory=dict)

    def programs(self) -> list[ProgramInputs]:
        """Return the programs, in the order the goal named them."""
        return [
            ProgramInputs(
                name,
                test_source,
                tuple(self.sources.get(name, ())),
                tuple(self.includes.get(name, ())),
            )
            for name, test_source in self.tests.items()
        ]


class _Argument(argparse.ArgumentParser):
    """A parser that raises where it would exit."""

    def error(self, message: str) -> None:  # type: ignore[override]
        """Raise the usage error, after printing the usage."""
        self.print_usage(sys.stderr)
        raise InputError(message)


def run(argv: Sequence[str] | None = None, stdin: BinaryIO | None = None) -> int:
    """Run the command and return its exit status.

    Args:
        argv: The arguments after the program's name, `sys.argv[1:]` when
            not given.
        stdin: The branch changes, `sys.stdin.buffer` when not given.

    Returns:
        0, or 2 on a usage or input error.
    """
    try:
        args = _parser().parse_args(argv)
        names, note = _changed(args, stdin or sys.stdin.buffer)
    except InputError as error:
        sys.stderr.write(f"mutationscope: {error}\n")
        return _ERROR_STATUS
    for name in names:
        sys.stdout.write(f"{name}\n")
    if note:
        sys.stdout.write(f"{note}\n")
    return 0


def _parser() -> argparse.ArgumentParser:
    parser = _Argument(prog="python -m tools.mutationscope")
    parser.add_argument("--inputs", required=True)
    parser.add_argument("--obj", required=True)
    parser.add_argument("--header-lists", required=True)
    parser.add_argument("--root", required=True)
    parser.add_argument("--every", action="append", default=[])
    parser.add_argument("--descriptions", nargs=2, metavar=("BASE", "BRANCH"))
    return parser


def _changed(args: argparse.Namespace, stdin: BinaryIO) -> tuple[list[str], str]:
    """Return the changed programs and the scope line, empty when there is none."""
    root = args.root.rstrip("/")
    normal = _normaliser(root, args.obj.rstrip("/"))
    goal = _read_goal(_read(Path(args.inputs)), normal)
    programs = goal.programs()
    changes = _read_changes(stdin.read(), normal)
    every = [_normaliser(root, "")(path) for path in args.every]
    described: frozenset[str] | None = frozenset()
    note = ""
    makefile = [change for change in changes if change.path == _MAKEFILE]
    if makefile:
        described = _described(args.descriptions, makefile)
        if described is None:
            every.append(_MAKEFILE)
            note = _COULD_NOT_COMPARE
        else:
            reached = sum(program.name in described for program in programs)
            note = (
                f"# the Makefile's change reaches {reached} of {len(programs)} programs"
            )
    names = changed_programs(
        changes,
        programs,
        goal.generated,
        goal.decoded,
        _bundles(Path(root)),
        _read_header_lists(Path(args.header_lists), _normaliser(root, "")),
        every,
        described or (),
    )
    return names, note


def _described(
    files: list[str] | None, makefile: list[Change]
) -> frozenset[str] | None:
    """Return the programs the Makefile's change reaches, or None.

    None says the descriptions can't be compared: there are none, or the
    Makefile was added or deleted.
    """
    if files is None or any(
        change.status is not Status.MODIFIED for change in makefile
    ):
        return None
    base, branch = (parse(_read(Path(path))) for path in files)
    return differing(base, branch)


def _normaliser(root: str, obj: str) -> Callable[[str], str]:
    """Return the function that makes a path the checkout's relative one."""

    def normal(path: str) -> str:
        if obj and (path == obj or path.startswith(obj + "/")):
            path = _BUILD_TREE + path[len(obj) :]
        elif path.startswith(root + "/"):
            path = path[len(root) + 1 :]
        parts = [part for part in path.split("/") if part not in ("", ".")]
        return "/".join(parts)

    return normal


def _read(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8")
    except OSError as error:
        raise InputError(f"cannot read {path}: {error.strerror}") from error


def _read_changes(data: bytes, normal: Callable[[str], str]) -> list[Change]:
    words = data.decode("utf-8", errors="surrogateescape").split("\0")
    if words and not words[-1]:
        words.pop()
    if len(words) % 2:
        raise InputError("the changes end after a status with no path")
    changes = []
    for status, path in zip(words[::2], words[1::2], strict=True):
        try:
            changes.append(Change(Status(status), normal(path)))
        except ValueError as error:
            raise InputError(f"unknown status {status!r} for {path!r}") from error
    return changes


def _read_goal(text: str, normal: Callable[[str], str]) -> _Goal:
    goal = _Goal()
    for line in text.splitlines():
        if not line.strip():
            continue
        words = line.split()
        if words[0] not in _KINDS or len(words) != _WORDS_A_LINE:
            raise InputError(f"malformed line in the inputs: {line}")
        kind, name, value = words[0], words[1], normal(words[2])
        if kind == "program":
            goal.tests[name] = value
        elif kind in ("source", "include"):
            _program(goal, name, line)
            (goal.sources if kind == "source" else goal.includes).setdefault(
                name, []
            ).append(value)
        else:
            (goal.generated if kind == "generated" else goal.decoded).setdefault(
                normal(name), []
            ).append(value)
    return goal


def _program(goal: _Goal, name: str, line: str) -> None:
    if name not in goal.tests:
        raise InputError(f"no program {name} before the line: {line}")


def _bundles(root: Path) -> list[str]:
    """Return each bundle's folder, read from the checkout's kind map.

    A line of the map is `<kind>/<id>`; until the bundles move under their
    kinds, the folder is `src/<id>`.
    """
    folders = []
    for line in _read(root / _KIND_MAP).splitlines():
        kind, slash, name = line.partition("/")
        if not (kind and slash and name) or "/" in name:
            raise InputError(f"malformed line in the kind map: {line}")
        folders.append(f"src/{name}")
    return sorted(folders)


def _read_header_lists(
    folder: Path, normal: Callable[[str], str]
) -> dict[str, list[str]] | None:
    """Read the units' `.d` files, or return None when there are none."""
    lists = {}
    for path in sorted(folder.glob("*.objs/**/*.d")):
        unit = path.relative_to(folder).as_posix().removesuffix(".d")
        if not unit.endswith(".entry"):
            lists[unit] = _headers(_read(path), normal)
    return lists or None


def _headers(text: str, normal: Callable[[str], str]) -> list[str]:
    """Return the headers a `.d` file names, continuation lines joined."""
    _target, _colon, deps = text.replace("\\\n", " ").partition(":")
    return [normal(word) for word in deps.split() if _HEADER.search(word)]
