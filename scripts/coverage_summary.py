"""Print kcov's line coverage of the scripts as one summary line.

Usage: coverage_summary.py DIR

DIR is kcov's report folder, which holds exactly one bats.*/coverage.json
(test-scaffolding R16). Exits non-zero, saying so, when it holds none or more.
"""

import json
import sys
from collections.abc import Sequence
from pathlib import Path


class ReportError(Exception):
    """The report folder does not hold exactly one coverage.json."""


def summary(report_dir: Path) -> str:
    """Return the summary line, raising ReportError when the report is not one."""
    paths = sorted(report_dir.glob("bats.*/coverage.json"))
    if len(paths) != 1:
        raise ReportError(
            f"expected one coverage.json under {report_dir}, found {len(paths)}"
        )
    stats = json.loads(paths[0].read_text())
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
