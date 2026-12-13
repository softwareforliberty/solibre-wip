"""Fixtures of the recorder's tests: a program to trace, and a way to trace it."""

from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path

import pytest

from tools.inputtrace.cli import main
from tools.inputtrace.tests.helpers import Recorder, Recording
from tools.inputtrace.tests.probe_source import PROBE
from tools.inputtrace.tests.supervise import supervised

_LIMIT_SECONDS = 3.0
_GRACE_SECONDS = 5.0


@pytest.fixture(scope="session")
def probe(tmp_path_factory: pytest.TempPathFactory) -> Path:
    """Build the program the tests trace."""
    folder = tmp_path_factory.mktemp("probe")
    source = folder / "probe.c"
    source.write_text(PROBE)
    program = folder / "probe"
    compiler = shutil.which("cc") or "cc"
    subprocess.run(  # noqa: S603 - a fixed compiler command
        [compiler, "-O0", "-pthread", "-o", str(program), str(source)], check=True
    )
    return program


@pytest.fixture
def root(tmp_path: Path) -> Path:
    """A folder the recorder takes the inputs in."""
    folder = tmp_path / "root"
    folder.mkdir()
    return folder


@pytest.fixture
def record(root: Path) -> Recorder:
    """Run the recorder on a program, in the test's root.

    The command line runs in this process's copy, in a session of its own and
    under a deadline, so a mutation tester's copy of the recorder is the one
    the tests drive, and one that hangs is killed with its processes.
    """

    def run(
        *program: str,
        limit_ms: int = 20000,
        env: dict[str, str] | None = None,
        root_folder: Path | None = None,
    ) -> Recording:
        args = [
            "--root",
            str(root_folder or root),
            "--limit-ms",
            str(limit_ms),
            "--",
            *program,
        ]
        merged = {**os.environ, **(env or {})}
        seconds = min(limit_ms / 1000, _LIMIT_SECONDS) + _GRACE_SECONDS
        done = supervised(lambda: main(args, merged), seconds=seconds)
        assert done.status is not None, f"killed after {seconds} s: {done.stderr}"
        return Recording(done.status, done.stdout, done.stderr)

    return run
