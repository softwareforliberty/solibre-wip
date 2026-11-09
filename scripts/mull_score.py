"""Score one C test program's Mull report, less the listed equivalent mutants.

Usage:
  mull_score.py score REPORT PROGRAM LIST MINIMUM SOURCE
  mull_score.py check-list LIST SOURCE...

score prints the result lines (test-scaffolding R19, R28) for Mull's Elements
report of the program testing SOURCE, and exits 1 when the score is under
MINIMUM percent, or when the list has a malformed line. check-list prints the
unused exclusions naming none of the SOURCEs, and exits 1 on a malformed line.
"""

import argparse
import json
import re
import sys
from collections.abc import Sequence
from pathlib import Path
from typing import Any, NamedTuple

_SURVIVED = {"Survived", "NoCoverage"}
_ROOT = "/os/"
_LIST_NAME = "equivalent-mutants.txt"
_ENTRY = re.compile(r"(\S+?):(\d+):(\d+): (\w+): (\S.*)")


class ListError(Exception):
    """The equivalent-mutant list has a malformed line."""


class Mutant(NamedTuple):
    """One mutant of a source, as Mull reports it."""

    line: int
    column: int
    mutator: str
    survived: bool

    def key(self, source: str) -> str:
        """Return the mutant's name in the list's form."""
        return f"{source}:{self.line}:{self.column}: {self.mutator}"


class Exclusion(NamedTuple):
    """One line of the equivalent-mutant list."""

    source: str
    mutant: str


def parse_list(lines: Sequence[str]) -> list[Exclusion]:
    """Return the list's exclusions, raising ListError on a malformed line."""
    exclusions = []
    for number, text in enumerate(lines, 1):
        if not text.strip() or text.startswith("#"):
            continue
        match = _ENTRY.fullmatch(text)
        if match is None:
            raise ListError(
                f"{_LIST_NAME}:{number}: expected "
                "<source>:<line>:<column>: <mutator>: <reason>"
            )
        source, line, column, mutator, _reason = match.groups()
        exclusions.append(Exclusion(source, f"{source}:{line}:{column}: {mutator}"))
    return exclusions


def read_mutants(report: dict[str, Any], source: str) -> list[Mutant]:
    """Return the report's mutants of the source, sorted for printing."""
    mutants = [
        Mutant(
            found["location"]["start"]["line"],
            found["location"]["start"]["column"],
            found["mutatorName"],
            found["status"] in _SURVIVED,
        )
        for path, entry in report.get("files", {}).items()
        if path.removeprefix(_ROOT) == source
        for found in entry.get("mutants", [])
    ]
    return sorted(mutants, key=lambda m: (m.line, m.column, m.mutator))


def unused_elsewhere(
    exclusions: Sequence[Exclusion], sources: Sequence[str]
) -> list[str]:
    """Return the unused lines for the exclusions naming none of the sources."""
    return [
        f"unused exclusion: {e.mutant}" for e in exclusions if e.source not in sources
    ]


def match_exclusions(
    source: str, survivors: set[str], exclusions: Sequence[Exclusion]
) -> tuple[set[str], list[str]]:
    """Return the survivors the source's exclusions cover, and the unused lines."""
    excluded: set[str] = set()
    unused = []
    for exclusion in exclusions:
        if exclusion.source != source:
            continue
        if exclusion.mutant in survivors and exclusion.mutant not in excluded:
            excluded.add(exclusion.mutant)
        else:
            unused.append(f"unused exclusion: {exclusion.mutant}")
    return excluded, unused


def result_lines(
    program: str,
    source: str,
    mutants: Sequence[Mutant],
    exclusions: Sequence[Exclusion],
    minimum: int,
) -> tuple[list[str], bool]:
    """Return the result lines, and whether the score meets the minimum."""
    survivors = {m.key(source) for m in mutants if m.survived}
    excluded, unused = match_exclusions(source, survivors, exclusions)
    counted = [m for m in mutants if m.key(source) not in excluded]
    left = [m for m in counted if m.survived]
    tenths = 1000 * (len(counted) - len(left)) // len(counted) if counted else 1000
    score = f"{tenths // 10}.{tenths % 10}"
    lines = [
        f"{program}: {score}% of {len(counted)} mutants ({len(excluded)} excluded)"
    ]
    lines.extend(f"{source}:{m.line}:{m.column}: {m.mutator}" for m in left)
    return [*lines, *unused], tenths >= 10 * minimum


def read_or_empty(path: Path) -> str:
    """Return the file's text, or "" when there is no such file."""
    try:
        return path.read_text()
    except FileNotFoundError:
        return ""


def parse_arguments(argv: Sequence[str]) -> argparse.Namespace:
    """Return the command line's arguments, exiting with usage on a bad one."""
    parser = argparse.ArgumentParser(prog="mull_score.py", description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    score = commands.add_parser("score")
    score.add_argument("report", type=Path)
    score.add_argument("program")
    score.add_argument("list", type=Path)
    score.add_argument("minimum", type=int)
    score.add_argument("source")
    check = commands.add_parser("check-list")
    check.add_argument("list", type=Path)
    check.add_argument("sources", nargs="+")
    return parser.parse_args(argv)


def main(argv: Sequence[str]) -> int:
    """Print the result lines for the arguments given, returning the exit."""
    args = parse_arguments(argv)
    try:
        exclusions = parse_list(read_or_empty(args.list).splitlines())
    except ListError as error:
        print(error, file=sys.stderr)
        return 1
    if args.command == "check-list":
        for line in unused_elsewhere(exclusions, args.sources):
            print(line)
        return 0
    text = read_or_empty(args.report)
    report = json.loads(text) if text else {}
    lines, passed = result_lines(
        args.program,
        args.source,
        read_mutants(report, args.source),
        exclusions,
        args.minimum,
    )
    print("\n".join(lines))
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
