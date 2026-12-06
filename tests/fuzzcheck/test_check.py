"""The runner's flow, with edges that record their calls."""

from __future__ import annotations

from collections.abc import Sequence
from pathlib import Path

from tools.fuzzcheck import core
from tools.fuzzcheck.check import Harness, Run, run_check

_WEEK = "2026-W49"


def _harness(name: str) -> Harness:
    return Harness(
        name=name,
        program=Path(f"/obj/{name}"),
        key_file=Path(f"/keys/{name}"),
        seeds=Path(f"/seeds/{name}"),
    )


class FakeEdges:
    """Edges that answer from tables and record what they were asked."""

    def __init__(self) -> None:
        self.calls: list[tuple[str, ...]] = []
        self.passed: dict[str, str] = {}
        self.corpora: dict[str, Path] = {}
        self.runs: dict[str, Run] = {}
        self.input_count = 40

    def pass_key(self, harness: Harness, week: str) -> str:
        self.calls.append(("pass_key", harness.name, week))
        return f"key-{harness.name}"

    def passed_commit(self, key: str) -> str | None:
        self.calls.append(("passed_commit", key))
        return self.passed.get(key)

    def corpus(self, harness: str) -> Path | None:
        self.calls.append(("corpus", harness))
        return self.corpora.get(harness)

    def count_inputs(self, folders: Sequence[Path]) -> int:
        self.calls.append(("count_inputs", *map(str, folders)))
        return self.input_count

    def empty_finds(self, harness: str) -> Path:
        self.calls.append(("empty_finds", harness))
        return Path(f"/finds/{harness}")

    def explore(
        self, harness: Harness, seconds: int, folders: Sequence[Path], finds: Path
    ) -> Run:
        self.calls.append(
            ("explore", harness.name, str(seconds), *map(str, folders), str(finds))
        )
        return self._run(harness.name)

    def replay(self, harness: Harness, folders: Sequence[Path], finds: Path) -> Run:
        self.calls.append(("replay", harness.name, *map(str, folders), str(finds)))
        return self._run(harness.name)

    def _run(self, harness: str) -> Run:
        return self.runs.get(
            harness, Run(status=0, find=None, log=Path(f"/logs/{harness}"), inputs=None)
        )

    def names(self, call: str) -> list[str]:
        return [entry[1] for entry in self.calls if entry[0] == call]


def _settings(
    *, explore_all: bool = False, budget: int = 600, time: int | None = None
) -> core.Settings:
    return core.Settings(explore_all=explore_all, budget=budget, time=time)


def _check(
    edges: FakeEdges,
    names: Sequence[str],
    *,
    built: Sequence[str] | None = None,
    settings: core.Settings | None = None,
) -> list[str]:
    results = run_check(
        settings or _settings(),
        _WEEK,
        [_harness(name) for name in names],
        set(names if built is None else built),
        edges,
    )
    return [result.line for result in results]


# Covers: fuzz-memory R1, R2
def test_a_harness_with_no_pass_record_is_explored_and_one_with_a_record_replayed() -> (
    None
):
    edges = FakeEdges()
    edges.passed["key-b"] = "0123456789ab"
    _check(edges, ["a", "b"])
    assert edges.names("explore") == ["a"]
    assert edges.names("replay") == ["b"]


# Covers: fuzz-memory R1
def test_fuzz_all_explores_a_harness_that_has_a_record() -> None:
    edges = FakeEdges()
    edges.passed["key-a"] = "0123456789ab"
    _check(edges, ["a"], settings=_settings(explore_all=True))
    assert edges.names("explore") == ["a"]
    assert edges.names("replay") == []


# Covers: fuzz-memory R2
def test_the_pass_key_is_asked_for_each_built_harness_and_the_week() -> None:
    edges = FakeEdges()
    _check(edges, ["a", "b"], built=["b"])
    assert ("pass_key", "b", _WEEK) in edges.calls
    assert ("passed_commit", "key-b") in edges.calls
    assert edges.names("pass_key") == ["b"]


# Covers: fuzz-memory R5
def test_each_explored_harness_runs_the_same_seconds() -> None:
    edges = FakeEdges()
    edges.passed["key-d"] = "0123456789ab"
    _check(edges, ["a", "b", "c", "d"])
    seconds = [call[2] for call in edges.calls if call[0] == "explore"]
    assert seconds == ["200", "200", "200"]


# Covers: fuzz-memory R5
def test_the_one_explored_harness_gets_the_whole_budget() -> None:
    edges = FakeEdges()
    edges.passed.update({"key-b": "x", "key-c": "x"})
    _check(edges, ["a", "b", "c"])
    assert [call[2] for call in edges.calls if call[0] == "explore"] == ["600"]


# Covers: fuzz-memory R6
def test_a_set_time_is_each_explored_harness_s_seconds() -> None:
    edges = FakeEdges()
    _check(edges, ["a", "b"], settings=_settings(time=7))
    assert [call[2] for call in edges.calls if call[0] == "explore"] == ["7", "7"]


# Covers: fuzz-memory R10
def test_a_harness_runs_over_its_seeds_and_its_fuzz_corpus_when_it_has_one() -> None:
    edges = FakeEdges()
    edges.corpora["b"] = Path("/store/b.1")
    _check(edges, ["a", "b"])
    explores = {call[1]: call for call in edges.calls if call[0] == "explore"}
    assert explores["a"][3:] == ("/seeds/a", "/finds/a")
    assert explores["b"][3:] == ("/seeds/b", "/store/b.1", "/finds/b")


# Covers: fuzz-memory R16
def test_the_harnesses_run_in_the_order_given() -> None:
    edges = FakeEdges()
    edges.passed["key-b"] = "x"
    _check(edges, ["c", "a", "b"])
    runs = [call[1] for call in edges.calls if call[0] in ("explore", "replay")]
    assert runs == ["c", "a", "b"]


# Covers: fuzz-memory R16, R22
def test_a_harness_that_did_not_build_has_its_line_and_the_rest_still_run() -> None:
    edges = FakeEdges()
    lines = _check(edges, ["a", "b", "c"], built=["a", "c"])
    assert lines[1] == "b: did not build"
    assert edges.names("explore") == ["a", "c"]
    assert [line.split(":")[0] for line in lines] == ["a", "b", "c"]


# Covers: fuzz-memory R16, R22
def test_a_harness_that_did_not_build_does_not_share_the_budget() -> None:
    edges = FakeEdges()
    _check(edges, ["a", "b"], built=["a"])
    assert [call[2] for call in edges.calls if call[0] == "explore"] == ["600"]


# Covers: fuzz-memory R18
def test_the_lines_say_the_seconds_and_the_inputs_of_both_corpora() -> None:
    edges = FakeEdges()
    edges.passed["key-b"] = "0123456789ab"
    edges.input_count = 12
    lines = _check(edges, ["a", "b"])
    assert lines[0] == "a: fuzzed 600 s, 12 inputs, 0 new"
    assert (
        lines[1] == "b: replayed 12 inputs, unchanged since it passed at 0123456789ab"
    )


# Covers: fuzz-memory R4, R18, R22
def test_a_run_that_found_or_failed_says_so_in_its_line() -> None:
    edges = FakeEdges()
    log = Path("/logs/x")
    edges.runs["a"] = Run(status=77, find="crash-1", log=log, inputs=None)
    edges.runs["b"] = Run(status=1, find=None, log=log, inputs=None)
    lines = _check(edges, ["a", "b"])
    assert lines[0] == ("a: found a failing input, kept at build/fuzz-finds/a/crash-1")
    assert lines[1] == "b: failed with no input saved"
