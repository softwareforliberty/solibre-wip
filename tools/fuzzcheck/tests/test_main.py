"""The entry point: settings, listing, building, wiring, printing and exit status."""

from __future__ import annotations

import os
import signal
import subprocess
import threading
from collections.abc import Sequence
from datetime import date
from pathlib import Path

import pytest

from tools.fuzzcheck import __main__ as entry
from tools.fuzzcheck.check import Edges, Harness, Merge, Run
from tools.fuzzcheck.make import MakeError

_ARGS = ["--store", "/store", "--commit", "the-commit"]
_DAY = date(2026, 12, 6)


def _harness(name: str) -> Harness:
    return Harness(
        name,
        Path(f"/obj/{name}"),
        Path(f"/keys/{name}"),
        Path(f"/seeds/{name}"),
        (Path(f"/deps/{name}.d"),),
        (),
    )


class FakeEdges:
    """Edges where every harness has a pass record, so each is replayed."""

    def __init__(self, scratch: Path, store: Path) -> None:
        self.scratch = scratch
        self.store = store
        self.recorded: list[tuple[str, str]] = []
        self.failing: set[str] = set()
        self.week = ""

    def pass_key(self, harness: Harness, week: str) -> str:
        self.week = week
        return f"key-{harness.name}"

    def passed_commit(self, key: str) -> str | None:
        return "0123456789ab"

    def corpus(self, harness: str) -> Path | None:
        return None

    def count_inputs(self, folders: Sequence[Path]) -> int:
        return 7

    def empty_finds(self, harness: str) -> Path:
        return Path(f"/finds/{harness}")

    def record_pass(self, key: str, commit: str) -> None:
        self.recorded.append((key, commit))

    def merge(self, harness: Harness, inputs: Path) -> Merge:
        return Merge(added=0, over=False, error=None)

    def explore(
        self,
        harness: Harness,
        seconds: int,
        folders: Sequence[Path],
        finds: Path,
        processes: int = 1,
    ) -> Run:
        return self.replay(harness, folders, finds)

    def replay(self, harness: Harness, folders: Sequence[Path], finds: Path) -> Run:
        log = self.scratch / f"{harness.name}.log"
        if harness.name in self.failing:
            log.write_text(f"libFuzzer report of {harness.name}\n", encoding="utf-8")
            return Run(status=1, find=None, log=log, inputs=None)
        log.write_text("quiet\n", encoding="utf-8")
        return Run(status=0, find=None, log=log, inputs=None)


class World:
    """A fake of the world the entry point wires: it records what was called."""

    def __init__(self, names: Sequence[str], built: Sequence[str] | None = None):
        self.names = list(names)
        self.built = set(self.names if built is None else built)
        self.calls: list[str] = []
        self.edges: FakeEdges | None = None
        self.failing: set[str] = set()
        self.list_error: Exception | None = None

    def harnesses(self) -> list[Harness]:
        self.calls.append("harnesses")
        if self.list_error is not None:
            raise self.list_error
        return [_harness(name) for name in self.names]

    def build(self, list_file: Path) -> set[str]:
        self.calls.append("build")
        return self.built

    def make_edges(self, store: Path, scratch: Path) -> Edges:
        self.edges = FakeEdges(scratch, store)
        self.edges.failing = self.failing
        return self.edges


def _wiring(world: World) -> entry.Wiring:
    return entry.Wiring(world.harnesses, world.build, world.make_edges)


def _go(
    world: World, env: dict[str, str] | None = None, args: Sequence[str] = _ARGS
) -> int:
    return entry.run(args, env or {}, _DAY, _wiring(world))


# Covers: fuzz-memory R18
def test_every_harness_passing_prints_its_lines_and_exits_0(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a", "b"])

    status = _go(world)

    captured = capsys.readouterr()
    assert status == 0
    assert captured.out == (
        "a: replayed 7 inputs, unchanged since it passed at 0123456789ab\n"
        "b: replayed 7 inputs, unchanged since it passed at 0123456789ab\n"
    )
    assert captured.err == ""


# Covers: fuzz-memory R17, R18
def test_a_failed_harness_exits_1_and_its_log_follows_the_lines_on_stderr(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a", "b"])
    world.failing = {"b"}

    status = _go(world)

    captured = capsys.readouterr()
    assert status == 1
    assert captured.out.splitlines() == [
        "a: replayed 7 inputs, unchanged since it passed at 0123456789ab",
        "b: failed with no input saved",
    ]
    assert "libFuzzer report of b" in captured.err
    assert "quiet" not in captured.err


# Covers: fuzz-memory R22
def test_a_harness_that_did_not_build_exits_1_and_is_named(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a", "b"], built=["a"])

    status = _go(world)

    captured = capsys.readouterr()
    assert status == 1
    assert "b: did not build" in captured.out.splitlines()


# Covers: fuzz-memory R7
def test_a_settings_error_exits_2_before_make_runs(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a"])

    status = _go(world, {"FUZZ_ALL": "yes"})

    captured = capsys.readouterr()
    assert status == 2
    assert captured.out == ""
    assert captured.err == "fuzz: FUZZ_ALL must be 0 or 1, not 'yes'\n"
    assert world.calls == []


# Covers: fuzz-memory R7, R8
def test_the_budget_is_checked_even_when_a_time_is_set(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a"])

    status = _go(world, {"FUZZ_TIME": "60", "FUZZ_BUDGET": "abc"})

    assert status == 2
    assert "FUZZ_BUDGET must be a whole number of seconds, not 'abc'" in (
        capsys.readouterr().err
    )
    assert world.calls == []


# Covers: fuzz-memory R8
def test_the_settings_come_from_the_environment(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a"])

    status = _go(world, {"FUZZ_ALL": "1", "FUZZ_TIME": "60"})

    assert status == 0
    assert capsys.readouterr().out.startswith("a: fuzzed 60 s, ")
    assert world.edges is not None
    assert world.edges.recorded == [("key-a", "the-commit")]


# Covers: fuzz-memory R2
def test_the_week_comes_from_the_day_given() -> None:
    world = World(["a"])

    _go(world)

    assert world.edges is not None
    assert world.edges.week == "2026-W49"


# Covers: fuzz-memory R22
def test_a_make_that_cannot_list_exits_1_with_its_reason(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a"])
    world.list_error = MakeError("could not list the harnesses")

    status = _go(world)

    captured = capsys.readouterr()
    assert status == 1
    assert captured.err == "fuzz: could not list the harnesses\n"
    assert world.calls == ["harnesses"]


# Covers: fuzz-memory R22
def test_a_tool_that_cannot_run_exits_1_with_its_reason(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a"])
    world.list_error = OSError("no such program")

    status = _go(world)

    assert status == 1
    assert capsys.readouterr().err == "fuzz: no such program\n"


# Covers: fuzz-memory R8
def test_the_store_and_commit_arguments_are_needed(
    capsys: pytest.CaptureFixture[str],
) -> None:
    world = World(["a"])

    with pytest.raises(SystemExit) as stopped:
        _go(world, args=["--commit", "the-commit"])

    assert stopped.value.code == 2
    assert world.calls == []
    assert "--store" in capsys.readouterr().err


# Covers: fuzz-memory R13
def test_a_sigterm_ends_the_run_and_the_child_it_waits_for(tmp_path: Path) -> None:
    pid_file = tmp_path / "pid"
    world = World(["a"])

    def build(_list_file: Path) -> set[str]:
        threading.Timer(1.0, os.kill, [os.getpid(), signal.SIGTERM]).start()
        subprocess.run(  # noqa: S603 - a fixed shell command
            ["/bin/sh", "-c", f"echo $$ >{pid_file}; exec sleep 60"], check=False
        )
        return set()

    wiring = entry.Wiring(world.harnesses, build, world.make_edges)
    before = signal.getsignal(signal.SIGTERM)

    with pytest.raises(SystemExit) as stopped:
        entry.run(_ARGS, {}, _DAY, wiring)

    assert stopped.value.code == 128 + signal.SIGTERM
    with pytest.raises(ProcessLookupError):
        os.kill(int(pid_file.read_text(encoding="utf-8")), 0)
    assert signal.getsignal(signal.SIGTERM) == before
