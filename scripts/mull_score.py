"""Score one C test program's Mull report, less the listed equivalent mutants.

Usage: mull_score.py REPORT PROGRAM LIST MINIMUM SOURCE...

REPORT is Mull's Elements report, or "-" for none: the unused exclusions
naming none of the SOURCEs are then printed. Otherwise the first SOURCE is
the one the program tests. Prints the result lines (test-scaffolding R19,
R28) and exits 1 when the score is under MINIMUM percent, or when the list
has a malformed line.
"""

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


def result_lines(
    program: str,
    source: str,
    mutants: Sequence[Mutant],
    exclusions: Sequence[Exclusion],
    minimum: int,
) -> tuple[list[str], bool]:
    """Return the result lines, and whether the score meets the minimum."""
    survivors = {
        f"{source}:{m.line}:{m.column}: {m.mutator}" for m in mutants if m.survived
    }
    excluded: set[str] = set()
    unused = []
    for exclusion in exclusions:
        if exclusion.source != source:
            continue
        if exclusion.mutant in survivors and exclusion.mutant not in excluded:
            excluded.add(exclusion.mutant)
        else:
            unused.append(f"unused exclusion: {exclusion.mutant}")
    counted = [
        m
        for m in mutants
        if f"{source}:{m.line}:{m.column}: {m.mutator}" not in excluded
    ]
    left = [m for m in counted if m.survived]
    tenths = 1000 * (len(counted) - len(left)) // len(counted) if counted else 1000
    score = f"{tenths // 10}.{tenths % 10}"
    lines = [
        f"{program}: {score}% of {len(counted)} mutants ({len(excluded)} excluded)"
    ]
    lines.extend(f"{source}:{m.line}:{m.column}: {m.mutator}" for m in left)
    return [*lines, *unused], tenths >= 10 * minimum


def main(argv: Sequence[str]) -> int:
    """Print the result lines for the arguments given, returning the exit."""
    report_path, program, list_path, minimum, *sources = argv
    path = Path(list_path)
    try:
        exclusions = parse_list(path.read_text().splitlines() if path.exists() else [])
    except ListError as error:
        print(error, file=sys.stderr)
        return 1
    if report_path == "-":
        for line in unused_elsewhere(exclusions, sources):
            print(line)
        return 0
    path = Path(report_path)
    report = json.loads(path.read_text()) if path.exists() else {}
    lines, passed = result_lines(
        program,
        sources[0],
        read_mutants(report, sources[0]),
        exclusions,
        int(minimum),
    )
    print("\n".join(lines))
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
