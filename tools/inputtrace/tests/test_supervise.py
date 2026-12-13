"""The supervisor of the recorder's tests: its deadline and its session."""

from __future__ import annotations

import ctypes
import os
import signal
import time
from pathlib import Path

from tools.inputtrace.tests.supervise import supervised


def _alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    return True


def test_a_call_returns_its_status_and_what_it_printed() -> None:
    def call() -> int:
        os.write(1, b"out")
        os.write(2, b"err")
        return 3

    done = supervised(call, seconds=10)
    assert (done.status, done.stdout, done.stderr) == (3, "out", "err")


def test_a_call_that_raises_is_status_70_and_names_the_error() -> None:
    def call() -> int:
        raise ValueError("boom")

    done = supervised(call, seconds=10)
    assert done.status == 70
    assert "ValueError: boom" in done.stderr


def test_a_call_that_exits_is_that_status() -> None:
    def call() -> int:
        raise SystemExit(2)

    assert supervised(call, seconds=10).status == 2


def test_a_call_past_the_deadline_is_killed_with_the_processes_it_started(
    tmp_path: Path,
) -> None:
    pids = tmp_path / "pid"

    def call() -> int:
        if os.fork() == 0:
            pids.write_text(f"{os.getpid()}\n")
            time.sleep(600)
        time.sleep(600)
        return 0

    done = supervised(call, seconds=1)
    assert done.status is None
    time.sleep(0.2)
    assert not _alive(int(pids.read_text()))


def test_a_call_that_asks_to_be_traced_and_stops_is_killed_at_the_deadline() -> None:
    def call() -> int:
        libc = ctypes.CDLL(None)
        libc.ptrace(0, 0, 0, 0)
        os.kill(os.getpid(), signal.SIGSTOP)
        return 0

    started = time.monotonic()
    done = supervised(call, seconds=1)
    assert done.status is None
    assert time.monotonic() - started < 30
