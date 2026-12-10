"""The recorder's command line.

    python -m tools.inputtrace --root <folder> --limit-ms <n> -- <program>...

Runs the program once under ptrace and prints `inputs <sha256>` on stdout, the
digest of the files inside the root that it read, or `unknown <reason>` when
they can't be known. The program's own stdout goes to stderr. Exits 0 with
the digest, 3 when the inputs are unknown, 2 on a usage error, and 128 plus
the signal when an INT or TERM ended the run, which prints nothing.
"""

from __future__ import annotations

import argparse
import os
import signal
import sys
from collections.abc import Iterator, Mapping, Sequence
from contextlib import contextmanager
from pathlib import Path
from types import FrameType

from tools.inputtrace import digest, trace
from tools.inputtrace.inputs import inputs
from tools.inputtrace.syscalls import NoTableError, table_for

_UNKNOWN_STATUS = 3
# Leak detection stops the world with a ptrace of its own, which can't work
# under ours.
_NO_LEAK_CHECK = "detect_leaks=0"


class _Signals:
    """The signal that asked for the run to end, as a handler recorded it."""

    def __init__(self) -> None:
        self.number = 0

    def record(self, number: int, _frame: FrameType | None) -> None:
        self.number = number

    @contextmanager
    def installed(self) -> Iterator[None]:
        """Record INT and TERM in the block, then put the handlers back."""
        numbers = (signal.SIGINT, signal.SIGTERM)
        previous = [signal.signal(number, self.record) for number in numbers]
        try:
            yield
        finally:
            for number, handler in zip(numbers, previous, strict=True):
                signal.signal(number, handler)


def _environment(env: Mapping[str, str]) -> dict[str, str]:
    made = dict(env)
    asan = made.get("ASAN_OPTIONS")
    made["ASAN_OPTIONS"] = f"{asan}:{_NO_LEAK_CHECK}" if asan else _NO_LEAK_CHECK
    return made


def _parse(args: Sequence[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(prog="python -m tools.inputtrace")
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--limit-ms", required=True, type=int)
    parser.add_argument("program", nargs="+")
    return parser.parse_args(args)


def _unknown(reason: str) -> int:
    print(f"unknown {reason}")
    return _UNKNOWN_STATUS


def main(args: Sequence[str], env: Mapping[str, str]) -> int:
    """Record one program's inputs and print their digest.

    Args:
        args: The command line's arguments.
        env: The environment the program runs in, with leak detection off.

    Returns:
        0 with the digest printed, 3 when the inputs are unknown, 128 plus
        the signal when one ended the run.
    """
    options = _parse(args)
    signals = _Signals()
    try:
        table = table_for(os.uname().machine)
        with signals.installed():
            recorded = trace.record(
                options.program,
                table=table,
                env=_environment(env),
                limit_seconds=options.limit_ms / 1000,
                stopped=lambda: signals.number,
            )
    except NoTableError as err:
        return _unknown(str(err))
    except trace.TraceError as err:
        return _unknown(str(err))
    except trace.StoppedError as err:
        return 128 + err.number
    if recorded.status != 0:
        return _unknown(f"exit {recorded.status}")
    found = inputs(recorded.events, lambda path: digest.inside(options.root, path))
    try:
        print(f"inputs {digest.digest(found)}")
    except digest.CannotReadError as err:
        return _unknown(str(err))
    return 0


def run() -> int:
    """Run the command line the process was given."""
    return main(sys.argv[1:], os.environ)
