"""Fixtures of the recorder's tests: a program to trace, and a way to trace it."""

from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path

import pytest
from inputtrace.helpers import Recorder, Recording
from inputtrace.probe_source import PROBE

from tools.inputtrace.cli import main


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
def record(root: Path, capfd: pytest.CaptureFixture[str]) -> Recorder:
    """Run the recorder on a program, in the test's root.

    The command line runs in this process, so a mutation tester's copy of the
    recorder is the one the tests drive.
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
        try:
            status = main(args, {**os.environ, **(env or {})})
        except SystemExit as usage:
            status = usage.code if isinstance(usage.code, int) else 1
        captured = capfd.readouterr()
        return Recording(status, captured.out, captured.err)

    return run
