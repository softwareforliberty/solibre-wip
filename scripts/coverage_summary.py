"""Print kcov's line coverage of the scripts as one summary line.

Usage: coverage_summary.py DIR

DIR is the report kcov --merge wrote from the audit's runs (test-scaffolding
R16, gate-speed R13), whose figures are in kcov-merged/coverage.json. Exits
non-zero, saying so, when it holds none.
"""

import json
import sys
from collections.abc import Sequence
from pathlib import Path


class ReportError(Exception):
    """The report folder holds no merged coverage.json."""


def summary(report_dir: Path) -> str:
    """Return the summary line, raising ReportError when there is no merged report."""
    path = report_dir / "kcov-merged" / "coverage.json"
    if not path.is_file():
        raise ReportError(f"expected kcov-merged/coverage.json under {report_dir}")
    stats = json.loads(path.read_text())
    percent = float(stats["percent_covered"])
    return (
        f"shell coverage: {percent:.1f}% of {stats['total_lines']} lines; "
        f"report: {report_dir}/index.html"
    )


def main(argv: Sequence[str]) -> int:
    """Print the summary line of the report folder given."""
    if len(argv) != 1:
        print("usage: coverage_summary.py DIR", file=sys.stderr)
        return 2
    try:
        print(summary(Path(argv[0])))
    except ReportError as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
