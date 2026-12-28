"""The runner's flow, with edges that record their calls."""

from __future__ import annotations

import threading
from collections.abc import Sequence
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from tools.fuzzcheck import core
from tools.fuzzcheck.check import Harness, Merge, Result, Run, run_check

_WEEK = "2026-W49"
_COMMIT = "abc123def456"


def _harness(name: str) -> Harness:
    return Harness(
        name=name,
        program=Path(f"/obj/{name}"),
        key_file=Path(f"/keys/{name}"),
        seeds=Path(f"/seeds/{name}"),
        header_lists=(Path(f"/deps/{name}.d"),),
        pins=(),
    )


class FakeEdges:
    """Edges that answer from tables and record what they were asked."""

    def __init__(self) -> None:
        self.calls: list[tuple[str, ...]] = []
        self.passed: dict[str, str] = {}
        self.corpora: dict[str, Path] = {}
        self.runs: dict[str, Run] = {}
        self.input_count = 40
        self.merges: dict[str, Merge] = {}
        self.processes: dict[str, int] = {}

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

    def record_pass(self, key: str, commit: str) -> None:
        self.calls.append(("record_pass", key, commit))

    def merge(self, harness: Harness, inputs: Path) -> Merge:
        self.calls.append(("merge", harness.name, str(inputs)))
        self.corpora[harness.name] = Path(f"/store/{harness.name}.2")
        return self.merges.get(harness.name, Merge(added=0, over=False, error=None))

    def explore(
        self,
        harness: Harness,
        seconds: int,
        folders: Sequence[Path],
        finds: Path,
        processes: int = 1,
    ) -> Run:
        self.calls.append(
            ("explore", harness.name, str(seconds), *map(str, folders), str(finds))
        )
        self.processes[harness.name] = processes
        return self._run(harness.name)

    def replay(self, harness: Harness, folders: Sequence[Path], finds: Path) -> Run:
        self.calls.append(("replay", harness.name, *map(str, folders), str(finds)))
        return self._run(harness.name)

    def _run(self, harness: str) -> Run:
        return self.runs.get(
            harness,
            Run(
                status=0,
                find=None,
                log=Path(f"/logs/{harness}"),
                inputs=Path(f"/scratch/{harness}"),
            ),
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
    processors: int = 1,
) -> list[str]:
    results = run_check(
        settings or _settings(),
        _WEEK,
        _COMMIT,
        [_harness(name) for name in names],
        set(names if built is None else built),
        edges,
        processors=processors,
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


# Covers: fuzz-memory R5
def test_a_lone_explored_harness_forks_over_every_processor_for_less_time() -> None:
    edges = FakeEdges()
    edges.passed.update({"key-b": "x", "key-c": "x"})
    _check(edges, ["a", "b", "c"], processors=10)
    assert [call[2] for call in edges.calls if call[0] == "explore"] == ["60"]
    assert edges.processes == {"a": 10}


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
    edges.runs["a"] = Run(status=77, find="crash-1", log=log, inputs=Path("/scratch/a"))
    edges.runs["b"] = Run(status=1, find=None, log=log, inputs=Path("/scratch/b"))
    lines = _check(edges, ["a", "b"])
    assert lines[0] == ("a: found a failing input, kept at build/fuzz-finds/a/crash-1")
    assert lines[1] == "b: failed with no input saved"


# Covers: fuzz-memory R11
def test_a_merge_follows_every_explored_run_with_its_new_inputs() -> None:
    edges = FakeEdges()
    edges.passed["key-b"] = "0123456789ab"
    _check(edges, ["a", "b", "c"])
    assert edges.names("merge") == ["a", "c"]
    assert ("merge", "a", "/scratch/a") in edges.calls


# Covers: fuzz-memory R11, R4
def test_a_merge_follows_an_explored_run_that_found_something_and_no_replay() -> None:
    edges = FakeEdges()
    edges.passed["key-b"] = "0123456789ab"
    edges.runs["a"] = Run(status=77, find="crash-1", log=Path("/l"), inputs=Path("/s"))
    edges.runs["b"] = Run(status=77, find="crash-2", log=Path("/l"), inputs=None)
    _check(edges, ["a", "b"])
    assert edges.names("merge") == ["a"]


# Covers: fuzz-memory R11
def test_the_merge_comes_after_the_run_and_before_the_count() -> None:
    edges = FakeEdges()
    _check(edges, ["a"])
    kinds = [call[0] for call in edges.calls]
    assert kinds.index("explore") < kinds.index("merge") < kinds.index("count_inputs")


# Covers: fuzz-memory R18
def test_the_inputs_are_counted_after_the_merge_in_the_new_version() -> None:
    edges = FakeEdges()
    _check(edges, ["a"])
    assert ("count_inputs", "/seeds/a", "/store/a.2") in edges.calls


# Covers: fuzz-memory R11, R18
def test_the_line_says_the_inputs_the_merge_added() -> None:
    edges = FakeEdges()
    edges.merges["a"] = Merge(added=5, over=False, error=None)
    assert _check(edges, ["a"])[0] == "a: fuzzed 600 s, 40 inputs, 5 new"


# Covers: fuzz-memory R12
def test_a_corpus_over_the_cap_ends_the_line_over_16_mib() -> None:
    edges = FakeEdges()
    edges.merges["a"] = Merge(added=5, over=True, error=None)
    assert _check(edges, ["a"])[0].endswith(", over 16 MiB")


# Covers: fuzz-memory R3
def test_a_pass_is_recorded_under_its_key_with_the_commit() -> None:
    edges = FakeEdges()
    _check(edges, ["a"])
    assert ("record_pass", "key-a", _COMMIT) in edges.calls


# Covers: fuzz-memory R3
def test_the_pass_is_recorded_after_the_merge_kept_the_corpus() -> None:
    edges = FakeEdges()
    _check(edges, ["a"])
    kinds = [call[0] for call in edges.calls]
    assert kinds.index("merge") < kinds.index("record_pass")


# Covers: fuzz-memory R3, R6
def test_a_run_under_a_minute_records_no_pass() -> None:
    edges = FakeEdges()
    _check(edges, ["a"], settings=_settings(time=59))
    assert edges.names("record_pass") == []
    _check(edges, ["a"], settings=_settings(time=60))
    assert edges.names("record_pass") == ["key-a"]


# Covers: fuzz-memory R3, R4
def test_no_pass_is_recorded_for_a_replay_a_find_or_a_failed_run() -> None:
    edges = FakeEdges()
    edges.passed["key-a"] = "0123456789ab"
    edges.runs["b"] = Run(status=77, find="crash-1", log=Path("/l"), inputs=Path("/s"))
    edges.runs["c"] = Run(status=1, find=None, log=Path("/l"), inputs=Path("/s"))
    _check(edges, ["a", "b", "c"])
    assert edges.names("record_pass") == []


# Covers: fuzz-memory R14
def test_a_corpus_the_store_could_not_keep_is_said_and_no_pass_is_recorded() -> None:
    edges = FakeEdges()
    edges.merges["a"] = Merge(added=0, over=False, error="store: no room")
    lines = _check(edges, ["a"])
    assert lines[0] == "a: fuzzed 600 s, could not keep its corpus: store: no room"
    assert edges.names("record_pass") == []


# Covers: fuzz-memory R14, R16
def test_a_corpus_not_kept_does_not_stop_the_next_harness() -> None:
    edges = FakeEdges()
    edges.merges["a"] = Merge(added=0, over=False, error="store: no room")
    _check(edges, ["a", "b"])
    assert edges.names("explore") == ["a", "b"]
    assert edges.names("record_pass") == ["key-b"]


def _results(
    edges: FakeEdges, names: Sequence[str], built: Sequence[str] | None = None
) -> list[Result]:
    return run_check(
        _settings(),
        _WEEK,
        _COMMIT,
        [_harness(name) for name in names],
        set(names if built is None else built),
        edges,
    )


# Covers: fuzz-memory R15
def test_each_harness_s_finds_folder_is_emptied_before_it_runs() -> None:
    edges = FakeEdges()
    edges.passed["key-b"] = "0123456789ab"
    _check(edges, ["a", "b"])
    kinds = [(call[0], call[1]) for call in edges.calls]
    assert kinds.index(("empty_finds", "a")) < kinds.index(("explore", "a"))
    assert kinds.index(("empty_finds", "b")) < kinds.index(("replay", "b"))


# Covers: fuzz-memory R15
def test_a_run_gets_the_finds_folder_that_was_emptied_for_it() -> None:
    edges = FakeEdges()
    _check(edges, ["a"])
    assert edges.calls[[c[0] for c in edges.calls].index("explore")][-1] == "/finds/a"


# Covers: fuzz-memory R15
def test_a_harness_that_did_not_build_has_no_finds_folder_emptied() -> None:
    edges = FakeEdges()
    _check(edges, ["a"], built=[])
    assert edges.names("empty_finds") == []


# Covers: fuzz-memory R17
def test_each_result_carries_the_log_of_its_run() -> None:
    edges = FakeEdges()
    edges.passed["key-b"] = "0123456789ab"
    results = _results(edges, ["a", "b", "c"], built=["a", "b"])
    assert [result.log for result in results] == [
        Path("/logs/a"),
        Path("/logs/b"),
        None,
    ]


# Covers: fuzz-memory R17, R22
def test_a_failing_harness_is_marked_failed_and_a_passing_one_is_not() -> None:
    edges = FakeEdges()
    edges.passed["key-b"] = "0123456789ab"
    edges.runs["a"] = Run(status=77, find="crash-1", log=Path("/l"), inputs=Path("/s"))
    edges.runs["d"] = Run(status=1, find=None, log=Path("/l"), inputs=Path("/s"))
    edges.merges["e"] = Merge(added=0, over=False, error="store: no room")
    results = _results(edges, ["a", "b", "c", "d", "e", "f"], built=list("abcdef")[:5])
    assert [result.failed for result in results] == [
        True,
        False,
        False,
        True,
        True,
        True,
    ]


# Covers: fuzz-memory R4, R17
def test_a_replay_with_a_find_is_marked_failed() -> None:
    edges = FakeEdges()
    edges.passed["key-a"] = "0123456789ab"
    edges.runs["a"] = Run(status=77, find="leak-1", log=Path("/l"), inputs=None)
    assert _results(edges, ["a"])[0].failed is True


class _MeetingEdges(FakeEdges):
    """Edges whose runs each wait for the other, which only overlap can end."""

    def __init__(self, parties: int) -> None:
        super().__init__()
        self.meeting = threading.Barrier(parties, timeout=5)

    def explore(
        self,
        harness: Harness,
        seconds: int,
        folders: Sequence[Path],
        finds: Path,
        processes: int = 1,
    ) -> Run:
        self.meeting.wait()
        return super().explore(harness, seconds, folders, finds, processes)


def test_harnesses_run_at_once_with_their_results_in_order() -> None:
    edges = _MeetingEdges(2)
    with ThreadPoolExecutor(max_workers=2) as pool:
        results = run_check(
            _settings(),
            _WEEK,
            _COMMIT,
            [_harness("a"), _harness("b")],
            {"a", "b"},
            edges,
            map_each=pool.map,
        )
    assert [result.harness for result in results] == ["a", "b"]
    assert sorted(edges.names("explore")) == ["a", "b"]
