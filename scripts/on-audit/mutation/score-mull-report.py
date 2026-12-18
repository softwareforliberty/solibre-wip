"""Score one C test program's Mull report, less the listed equivalent mutants.

When:    the audit's C mutation tests, once per program, and its check of
         the equivalent-mutant list.
How:     run with the dev image's Python, in the dev container.
Started: on-audit/mutation/steps-and-settings.sh, scripts/on-audit/audit.bash.

Usage:
  score-mull-report.py score REPORT PROGRAM LIST MINIMUM SOURCES
  score-mull-report.py check-list LIST SOURCES...

score prints the result lines (test-scaffolding R19, R28) for Mull's Elements
report of the program testing SOURCES, and exits 1 when the score is under
MINIMUM percent, or when the list has a malformed line. SOURCES is one source
or several separated by commas (the generated codecs' test mutates all of
them), and their mutants are scored together. check-list prints the unused
exclusions naming none of the SOURCES, and exits 1 on a malformed line.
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

    source: str
    line: int
    column: int
    mutator: str
    survived: bool

    def key(self) -> str:
        """Return the mutant's name in the list's form."""
        return f"{self.source}:{self.line}:{self.column}: {self.mutator}"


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


def split_sources(text: str) -> list[str]:
    """Return the sources a comma-separated argument names."""
    return [source for source in text.split(",") if source]


def read_mutants(report: dict[str, Any], sources: Sequence[str]) -> list[Mutant]:
    """Return the report's mutants of the sources, sorted for printing."""
    mutants = [
        Mutant(
            source,
            found["location"]["start"]["line"],
            found["location"]["start"]["column"],
            found["mutatorName"],
            found["status"] in _SURVIVED,
        )
        for path, entry in report.get("files", {}).items()
        if (source := path.removeprefix(_ROOT)) in sources
        for found in entry.get("mutants", [])
    ]
    return sorted(mutants, key=lambda m: (m.source, m.line, m.column, m.mutator))


def unused_elsewhere(
    exclusions: Sequence[Exclusion], sources: Sequence[str]
) -> list[str]:
    """Return the unused lines for the exclusions naming none of the sources."""
    return [
        f"unused exclusion: {e.mutant}" for e in exclusions if e.source not in sources
    ]


def match_exclusions(
    sources: Sequence[str], survivors: set[str], exclusions: Sequence[Exclusion]
) -> tuple[set[str], list[str]]:
    """Return the survivors the sources' exclusions cover, and the unused lines."""
    excluded: set[str] = set()
    unused = []
    for exclusion in exclusions:
        if exclusion.source not in sources:
            continue
        if exclusion.mutant in survivors and exclusion.mutant not in excluded:
            excluded.add(exclusion.mutant)
        else:
            unused.append(f"unused exclusion: {exclusion.mutant}")
    return excluded, unused


def result_lines(
    program: str,
    sources: Sequence[str],
    mutants: Sequence[Mutant],
    exclusions: Sequence[Exclusion],
    minimum: int,
) -> tuple[list[str], bool]:
    """Return the result lines, and whether the score meets the minimum."""
    survivors = {m.key() for m in mutants if m.survived}
    excluded, unused = match_exclusions(sources, survivors, exclusions)
    counted = [m for m in mutants if m.key() not in excluded]
    left = [m for m in counted if m.survived]
    tenths = 1000 * (len(counted) - len(left)) // len(counted) if counted else 1000
    score = f"{tenths // 10}.{tenths % 10}"
    lines = [
        f"{program}: {score}% of {len(counted)} mutants ({len(excluded)} excluded)"
    ]
    lines.extend(f"{m.source}:{m.line}:{m.column}: {m.mutator}" for m in left)
    return [*lines, *unused], tenths >= 10 * minimum


def read_or_empty(path: Path) -> str:
    """Return the file's text, or "" when there is no such file."""
    try:
        return path.read_text()
    except FileNotFoundError:
        return ""


def parse_arguments(argv: Sequence[str]) -> argparse.Namespace:
    """Return the command line's arguments, exiting with usage on a bad one."""
    parser = argparse.ArgumentParser(prog="score-mull-report.py", description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    score = commands.add_parser("score")
    score.add_argument("report", type=Path)
    score.add_argument("program")
    score.add_argument("list", type=Path)
    score.add_argument("minimum", type=int)
    score.add_argument("sources", type=split_sources)
    check = commands.add_parser("check-list")
    check.add_argument("list", type=Path)
    check.add_argument("sources", nargs="+", type=split_sources)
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
        sources = [source for group in args.sources for source in group]
        for line in unused_elsewhere(exclusions, sources):
            print(line)
        return 0
    text = read_or_empty(args.report)
    report = json.loads(text) if text else {}
    lines, passed = result_lines(
        args.program,
        args.sources,
        read_mutants(report, args.sources),
        exclusions,
        args.minimum,
    )
    print("\n".join(lines))
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
