"""The edge to make: which harnesses the Makefile defines, and building them.

The Makefile owns what each harness is; this module is the only one that knows
the form of its listing.
"""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

from tools.fuzzcheck.check import Harness
from tools.fuzzcheck.core import FuzzCheckError


class MakeError(FuzzCheckError):
    """Make could not be run, or its listing could not be read."""


def harnesses() -> list[Harness]:
    """List the harnesses the Makefile defines, in the order they run.

    Returns:
        One harness for each line of the `_print-fuzz-harnesses` goal.

    Raises:
        MakeError: If make cannot list them or prints a line that is not a
            harness.
    """
    listing = _run(["make", "-s", "_print-fuzz-harnesses"], capture=True)
    if listing.returncode != 0:
        raise MakeError("could not list the harnesses")
    return [_harness(line) for line in listing.stdout.splitlines() if line.strip()]


def build(list_file: Path) -> set[str]:
    """Build every harness, a job for each processor, going on past a failure.

    Make's own output goes to stderr, where a failed check shows it.

    Args:
        list_file: Where the Makefile appends the name of each harness it
            built.

    Returns:
        The names of the harnesses that built.

    Raises:
        MakeError: If make cannot be run.
    """
    list_file.write_text("", encoding="utf-8")
    jobs = f"-j{os.cpu_count() or 1}"
    _run(["make", jobs, "-k", "-s", "_fuzz-programs", f"FUZZ_BUILT={list_file}"])
    return set(list_file.read_text(encoding="utf-8").split())


def _harness(line: str) -> Harness:
    fields = line.split()
    split = fields.index("--") if "--" in fields else len(fields)
    head, pins = fields[:split], fields[split + 1 :]
    if len(head) < 5 or (split < len(fields) and not pins):
        raise MakeError(f"not a harness: '{line}'")
    name, program, key_file, seeds, *header_lists = head
    return Harness(
        name=name,
        program=Path(program),
        key_file=Path(key_file),
        seeds=Path(seeds),
        header_lists=tuple(Path(path) for path in header_lists),
        pins=tuple(Path(path) for path in pins),
    )


def _run(
    command: list[str], *, capture: bool = False
) -> subprocess.CompletedProcess[str]:
    try:
        return subprocess.run(  # noqa: S603 - the command is this module's own
            command,
            check=False,
            text=True,
            stdout=subprocess.PIPE if capture else sys.stderr,
            stderr=sys.stderr,
        )
    except OSError as err:
        raise MakeError(f"could not run make: {err}") from err
