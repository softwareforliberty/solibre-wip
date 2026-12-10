"""Fixtures of the recorder's tests: a program to trace, and a way to trace it."""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest
from inputtrace.helpers import Recorder, Recording
from inputtrace.probe_source import PROBE

_REPO = Path(__file__).resolve().parents[2]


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
    """Run the recorder on a program, in the test's root."""

    def run(
        *program: str,
        limit_ms: int = 20000,
        env: dict[str, str] | None = None,
        root_folder: Path | None = None,
    ) -> Recording:
        done = subprocess.run(  # noqa: S603 - this repository's own module
            [
                sys.executable,
                "-m",
                "tools.inputtrace",
                "--root",
                str(root_folder or root),
                "--limit-ms",
                str(limit_ms),
                "--",
                *program,
            ],
            check=False,
            capture_output=True,
            text=True,
            cwd=_REPO,
            env={**os.environ, **(env or {})},
        )
        return Recording(done.returncode, done.stdout, done.stderr)

    return run
