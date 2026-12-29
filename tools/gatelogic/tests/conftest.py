"""Fixtures of the gate logic's tests."""

from __future__ import annotations

import subprocess
from collections.abc import Iterator
from pathlib import Path

import pytest

from tools.gatelogic.shell import run_bash


@pytest.fixture
def fake_lint(tmp_path: Path) -> Iterator[subprocess.Popen[bytes]]:
    """Start a process that passes for a write's background lint.

    The late lint report stops only a process whose command names
    lint-in-background.bash, as the real one's does.
    """
    script = tmp_path / "lint-in-background.bash"
    script.write_text("sleep 60\n", encoding="utf-8")
    process = subprocess.Popen(  # noqa: S603 - a fixed command of the test's
        ["bash", str(script)],  # noqa: S607
    )
    yield process
    process.kill()
    process.wait()


@pytest.fixture
def checkout(tmp_path: Path) -> Path:
    """Make a git checkout of one commit, its build folder ignored."""
    folder = tmp_path / "checkout"
    folder.mkdir()
    (folder / ".gitignore").write_text("build/\n", encoding="utf-8")
    (folder / "a.txt").write_text("a\n", encoding="utf-8")
    made = run_bash(
        "git init -q -b main && git add -A && git commit -qm base",
        cwd=folder,
    )
    assert made.status == 0, made.output
    return folder
