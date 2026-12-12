"""The recorder as a library, the command line's second entry point.

`trace_inputs` runs a command under the recorder and returns the inputs it
read inside a folder, by the rules the command line digests them by. It
raises `UnknownInputs` when they can't be known, as the command line prints
`unknown <reason>`.
"""

from __future__ import annotations

import os
from collections.abc import Callable, Iterable, Mapping, Sequence
from pathlib import Path

from tools.inputtrace import digest, trace
from tools.inputtrace.digest import CannotReadError
from tools.inputtrace.inputs import Access, Input, inputs
from tools.inputtrace.syscalls import NoTableError, table_for

__all__ = [
    "Access",
    "CannotReadError",
    "Input",
    "UnknownInputs",
    "Values",
    "input_lines",
    "trace_inputs",
]

# Leak detection stops the world with a ptrace of its own, which can't work
# under ours.
_NO_LEAK_CHECK = "detect_leaks=0"


class UnknownInputs(Exception):  # noqa: N818 - the name the spec gives it
    """A run whose inputs can't be known.

    Attributes:
        reason: Why, as the command line prints it after `unknown `.
    """

    def __init__(self, reason: str) -> None:
        """Keep the reason."""
        super().__init__(reason)
        self.reason = reason


def environment(env: Mapping[str, str]) -> dict[str, str]:
    """Add leak detection's switch-off to the environment of a traced run."""
    made = dict(env)
    asan = made.get("ASAN_OPTIONS")
    made["ASAN_OPTIONS"] = f"{asan}:{_NO_LEAK_CHECK}" if asan else _NO_LEAK_CHECK
    return made


def trace_inputs(
    argv: Sequence[str],
    root: Path,
    env: Mapping[str, str],
    limit_seconds: float,
) -> list[Input]:
    """Run a command under the recorder and find the inputs it read.

    Args:
        argv: The command and its arguments.
        root: The folder the inputs must lie in.
        env: The environment the command runs in, with leak detection off.
        limit_seconds: How long the run may take, in all.

    Returns:
        The distinct inputs inside the root, sorted by path and access.

    Raises:
        UnknownInputs: If the command exits other than 0, runs past the
            limit, or can't be traced.
    """
    try:
        table = table_for(os.uname().machine)
        recorded = trace.record(
            argv,
            table=table,
            env=environment(env),
            limit_seconds=limit_seconds,
            stopped=lambda: 0,
        )
    except (NoTableError, trace.TraceError) as err:
        raise UnknownInputs(str(err)) from err
    if recorded.status != 0:
        raise UnknownInputs(f"exit {recorded.status}")
    return inputs(recorded.events, lambda path: digest.inside(root, path))


class Values:
    """A cache of what each input's path holds, by access and path.

    A value that can't be read is not kept, so asking again reads again.
    """

    def __init__(self, read: Callable[[Access, str], str] = digest.value) -> None:
        """Start empty.

        Args:
            read: How a value is read from the file system.
        """
        self._read = read
        self._kept: dict[tuple[Access, str], str] = {}

    def of(self, access: Access, path: str) -> str:
        """Give the value of a path, reading it the first time only.

        Raises:
            CannotReadError: If the value can't be read.
        """
        key = (access, path)
        if key not in self._kept:
            self._kept[key] = self._read(access, path)
        return self._kept[key]


def input_lines(found: Iterable[Input], values: Values) -> list[str]:
    """Make the digest's lines of the inputs, reading each value once.

    Args:
        found: The inputs.
        values: The cache the values are read through.

    Returns:
        The lines `digest.lines` makes for the same inputs.

    Raises:
        CannotReadError: If a value can't be read.
    """
    return digest.lines(found, values.of)
