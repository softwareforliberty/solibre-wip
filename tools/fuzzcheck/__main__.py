"""The fuzz check: `python -m tools.fuzzcheck --store <dir> --commit <hash>`.

Reads FUZZ_ALL, FUZZ_BUDGET and FUZZ_TIME from the environment, explores or
replays each harness the Makefile defines, prints one line for each to stdout
and the output of each that failed to stderr. Exits 0 when every harness
passed, 1 when any failed and 2 on a settings error.
"""

from __future__ import annotations

import argparse
import os
import signal
import sys
import tempfile
from collections.abc import Callable, Iterator, Mapping, Sequence
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from dataclasses import dataclass
from datetime import date, datetime, timezone
from pathlib import Path
from types import FrameType

from tools.fuzzcheck import make
from tools.fuzzcheck.check import Edges, Harness, Result, run_check
from tools.fuzzcheck.core import (
    FuzzCheckError,
    Settings,
    SettingsError,
    iso_week,
    parse_settings,
)
from tools.fuzzcheck.fuzzer import Fuzzer
from tools.fuzzcheck.store import Store

_FINDS_ROOT = Path("build/fuzz-finds")


@dataclass(frozen=True)
class Wiring:
    """The calls the entry point makes of the world, which tests replace.

    Attributes:
        harnesses: Lists the harnesses the Makefile defines.
        build: Builds them, given the file to list the built ones in.
        make_edges: Makes the flow's edges, given the store's folder and a
            scratch folder.
        jobs: How many harnesses run at once.
    """

    harnesses: Callable[[], list[Harness]]
    build: Callable[[Path], set[str]]
    make_edges: Callable[[Path, Path], Edges]
    jobs: int = 1


class _Edges:
    """The flow's edges: the store's calls and the fuzzer's, side by side."""

    def __init__(self, store: Store, fuzzer: Fuzzer) -> None:
        self.pass_key = store.pass_key
        self.passed_commit = store.passed_commit
        self.record_pass = store.record_pass
        self.corpus = store.corpus
        self.merge = store.merge
        self.count_inputs = fuzzer.count_inputs
        self.empty_finds = fuzzer.empty_finds
        self.explore = fuzzer.explore
        self.replay = fuzzer.replay


def _terminate(signum: int, _frame: FrameType | None) -> None:
    raise SystemExit(128 + signum)


@contextmanager
def _ended_by_signals() -> Iterator[None]:
    """End the block by SystemExit on SIGTERM or SIGHUP, as the store does.

    The exit unwinds the runs in progress, which kill their children, and
    removes the scratch folder; the handlers are put back after.
    """
    signals = (signal.SIGTERM, signal.SIGHUP)
    previous = [signal.signal(number, _terminate) for number in signals]
    try:
        yield
    finally:
        for number, handler in zip(signals, previous, strict=True):
            signal.signal(number, handler)


def _make_edges(store: Path, scratch: Path) -> Edges:
    return _Edges(Store(store, scratch), Fuzzer(_FINDS_ROOT, scratch))


def run(
    args: Sequence[str], env: Mapping[str, str], today: date, wiring: Wiring
) -> int:
    """Run the fuzz check and return its exit status.

    Args:
        args: The command line's arguments.
        env: The environment's variables.
        today: The day, in UTC, for the pass keys' week.
        wiring: The calls it makes of the world.

    Returns:
        0 when every harness passed, 1 when any failed, 2 on a settings error.
    """
    parser = argparse.ArgumentParser(prog="python -m tools.fuzzcheck")
    parser.add_argument("--store", required=True, type=Path)
    parser.add_argument("--commit", required=True)
    options = parser.parse_args(args)
    try:
        settings = parse_settings(env)
    except SettingsError as err:
        print(f"fuzz: {err}", file=sys.stderr)
        return 2
    try:
        with _ended_by_signals(), tempfile.TemporaryDirectory() as scratch:
            results = _check(settings, today, options, Path(scratch), wiring)
            _report(results)
    except (FuzzCheckError, OSError) as err:
        print(f"fuzz: {err}", file=sys.stderr)
        return 1
    return 1 if any(result.failed for result in results) else 0


def _report(results: Sequence[Result]) -> None:
    """Print each result's line, then the output of each harness that failed.

    The logs are in the scratch folder, so this runs before it is removed.
    """
    for result in results:
        print(result.line)
    for result in results:
        if result.failed and result.log:
            print(f"--- {result.harness} ---", file=sys.stderr)
            log = result.log.read_text(encoding="utf-8", errors="replace")
            print(log, end="", file=sys.stderr)


def _check(
    settings: Settings,
    today: date,
    options: argparse.Namespace,
    scratch: Path,
    wiring: Wiring,
) -> list[Result]:
    harnesses = wiring.harnesses()
    built = wiring.build(scratch / "built")
    edges = wiring.make_edges(options.store, scratch)
    with ThreadPoolExecutor(max_workers=wiring.jobs) as pool:
        return run_check(
            settings,
            iso_week(today),
            options.commit,
            harnesses,
            built,
            edges,
            map_each=pool.map,
            processors=wiring.jobs,
        )


def _processors() -> int:
    """Return the processors this process may run on, its CPU set's if any.

    A checkout's container may be held to some of the machine's CPUs
    (build/instance-cpus), which os.cpu_count doesn't see.
    """
    try:
        return len(os.sched_getaffinity(0)) or 1
    except AttributeError:
        return os.cpu_count() or 1


def main() -> int:
    """Run the fuzz check against the real Makefile, store and libFuzzer."""
    wiring = Wiring(make.harnesses, make.build, _make_edges, _processors())
    today = datetime.now(tz=timezone.utc).date()
    return run(sys.argv[1:], os.environ, today, wiring)


if __name__ == "__main__":
    raise SystemExit(main())
