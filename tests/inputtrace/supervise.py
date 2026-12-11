"""Run a recorder call in a session of its own, under a deadline.

The recorder forks and traces. A mutation tester's copy of it can leave a
process stopped, or a copy of the test runner running, so the call runs in a
forked child that leads a session. When the child is not done by the
deadline, the whole session is killed and the call counts as failed, so no
mutant can hang the tests or leave a process behind.
"""

from __future__ import annotations

import os
import signal
import sys
import tempfile
import time
import traceback
from collections.abc import Callable
from dataclasses import dataclass

_POLL_SECONDS = 0.005
_USAGE_FAILURE = 70


@dataclass(frozen=True)
class Supervised:
    """What a supervised call returned and printed.

    Attributes:
        status: What the call returned, or None when its session was killed.
        stdout: What the session wrote to its standard output.
        stderr: What the session wrote to its standard error.
    """

    status: int | None
    stdout: str
    stderr: str


def _child(call: Callable[[], int], out: int, err: int, report: int) -> None:
    """Run the call as a session's leader, report its status and never return."""
    status = _USAGE_FAILURE
    try:
        os.setsid()
        os.dup2(out, 1)
        os.dup2(err, 2)
        # The test runner may have replaced the streams, so name the two.
        sys.stdout = os.fdopen(1, "w", closefd=False)
        sys.stderr = os.fdopen(2, "w", closefd=False)
        try:
            status = call()
        except SystemExit as usage:
            status = usage.code if isinstance(usage.code, int) else 1
        except BaseException:  # Reported to the test, then the child exits.
            traceback.print_exc()
        sys.stdout.flush()
        sys.stderr.flush()
        os.write(report, str(status).encode())
    finally:
        os._exit(0)


def _finished(pid: int, deadline: float) -> bool:
    """Wait for the child until the deadline, and tell whether it ended."""
    while time.monotonic() < deadline:
        waited, status = os.waitpid(pid, os.WNOHANG)
        # A child that asked to be traced, as a mutated recorder's does,
        # is reported when it stops, though it has not ended.
        if waited and (os.WIFEXITED(status) or os.WIFSIGNALED(status)):
            return True
        time.sleep(_POLL_SECONDS)
    return False


def _reap(pid: int) -> None:
    """Wait until the killed child has ended, whatever stops it reports."""
    while True:
        _waited, status = os.waitpid(pid, 0)
        if os.WIFEXITED(status) or os.WIFSIGNALED(status):
            return


def _read(stream: int) -> str:
    os.lseek(stream, 0, os.SEEK_SET)
    chunks = []
    while chunk := os.read(stream, 1 << 16):
        chunks.append(chunk)
    return b"".join(chunks).decode(errors="replace")


def supervised(call: Callable[[], int], *, seconds: float) -> Supervised:
    """Run a call in a session of its own, and kill the session at a deadline.

    Args:
        call: What to run; it returns a status.
        seconds: How long the call may take.

    Returns:
        Its status, or None when it was killed, and what it printed.
    """
    with (
        tempfile.TemporaryFile() as out,
        tempfile.TemporaryFile() as err,
        tempfile.TemporaryFile() as report,
    ):
        pid = os.fork()
        if pid == 0:
            _child(call, out.fileno(), err.fileno(), report.fileno())
        if not _finished(pid, time.monotonic() + seconds):
            os.killpg(pid, signal.SIGKILL)
            _reap(pid)
            status = None
        else:
            said = _read(report.fileno())
            status = int(said) if said else None
        return Supervised(status, _read(out.fileno()), _read(err.fileno()))
