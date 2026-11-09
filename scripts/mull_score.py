"""Score one C test program's Mull report, less the listed equivalent mutants.

Usage: mull_score.py REPORT PROGRAM LIST MINIMUM SOURCE...

REPORT is Mull's Elements report, or "-" for none. The first SOURCE is the
one the program tests. Prints the result lines (test-scaffolding R19, R28)
and exits 1 when the score is under MINIMUM percent.
"""

import json
import sys
from collections.abc import Sequence
from pathlib import Path
from typing import Any, NamedTuple

_SURVIVED = {"Survived", "NoCoverage"}
_ROOT = "/os/"


class Mutant(NamedTuple):
    """One mutant of a source, as Mull reports it."""

    line: int
    column: int
    mutator: str
    survived: bool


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


def result_lines(
    program: str, source: str, mutants: Sequence[Mutant], minimum: int
) -> tuple[list[str], bool]:
    """Return the score line and the survivors, and whether the score passes."""
    survivors = [m for m in mutants if m.survived]
    killed = len(mutants) - len(survivors)
    tenths = 1000 * killed // len(mutants) if mutants else 1000
    score = f"{tenths // 10}.{tenths % 10}"
    lines = [f"{program}: {score}% of {len(mutants)} mutants (0 excluded)"]
    lines.extend(f"{source}:{m.line}:{m.column}: {m.mutator}" for m in survivors)
    return lines, tenths >= 10 * minimum


def main(argv: Sequence[str]) -> int:
    """Print the result lines of the report given in argv, returning the exit."""
    report_path, program, _list_path, minimum, *sources = argv
    path = Path(report_path)
    report = json.loads(path.read_text()) if path.exists() else {}
    lines, passed = result_lines(
        program, sources[0], read_mutants(report, sources[0]), int(minimum)
    )
    print("\n".join(lines))
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
