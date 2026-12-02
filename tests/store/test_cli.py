"""The store's command line: its lock command and its usage errors."""

# Covers: shared-store R12
from __future__ import annotations

import subprocess
import sys
import time
from pathlib import Path

import pytest

from tools.store import main

ROOT = Path(__file__).resolve().parents[2]


def run_main(store: Path, *args: str) -> int:
    return main(["--store", str(store), *args])


def test_lock_passes_the_commands_status_through(tmp_path: Path) -> None:
    assert run_main(tmp_path, "lock", "n", "--", "sh", "-c", "exit 3") == 3


def test_lock_runs_the_command_and_makes_its_lock_file(tmp_path: Path) -> None:
    marker = tmp_path / "ran"

    status = run_main(tmp_path, "lock", "n", "--", "touch", str(marker))

    assert status == 0
    assert marker.exists()
    assert (tmp_path / "locks" / "n").is_file()


def test_lock_fails_with_127_for_a_command_that_does_not_exist(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert run_main(tmp_path, "lock", "n", "--", "no-such-command-here") == 127
    assert capsys.readouterr().err == "store: cannot run no-such-command-here\n"


@pytest.mark.subprocess
def test_two_locks_of_one_name_run_their_commands_one_after_the_other(
    tmp_path: Path,
) -> None:
    log = tmp_path / "log"
    script = f"echo start >>{log}; sleep 0.4; echo end >>{log}"
    command = [sys.executable, "-m", "tools.store", "--store", str(tmp_path)]
    command += ["lock", "n", "--", "sh", "-c", script]

    first = subprocess.Popen(command, cwd=ROOT)  # noqa: S603 - fixed arguments
    time.sleep(0.1)
    second = subprocess.Popen(command, cwd=ROOT)  # noqa: S603 - fixed arguments
    assert (first.wait(), second.wait()) == (0, 0)

    assert log.read_text(encoding="utf-8").split() == ["start", "end"] * 2


@pytest.mark.parametrize(
    "args",
    [
        [],
        ["lock"],
        ["lock", "n"],
        ["lock", "n", "--"],
        ["lock", "n", "echo"],
        ["lock", "a/b", "--", "true"],
        ["no-such-command"],
    ],
)
def test_misuse_prints_the_message_and_returns_2(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], args: list[str]
) -> None:
    assert run_main(tmp_path, *args) == 2
    assert capsys.readouterr().err.startswith("store: ")


def test_a_missing_store_option_returns_2(
    capsys: pytest.CaptureFixture[str],
) -> None:
    assert main(["lock", "n", "--", "true"]) == 2
    assert capsys.readouterr().err == "store: usage: --store <dir> <command>\n"
