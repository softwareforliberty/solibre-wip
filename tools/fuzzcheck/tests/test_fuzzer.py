"""The fuzzer edge, against real libFuzzer and a tiny harness."""

from __future__ import annotations

from pathlib import Path

import pytest

from tools.fuzzcheck.check import Harness
from tools.fuzzcheck.fuzzer import Fuzzer
from tools.fuzzcheck.store import Store


@pytest.fixture
def fuzzer(tmp_path: Path) -> Fuzzer:
    (tmp_path / "scratch").mkdir()
    return Fuzzer(tmp_path / "finds", tmp_path / "scratch")


def make_harness(tmp_path: Path, program: Path, **seeds: str) -> Harness:
    folder = tmp_path / "seeds"
    folder.mkdir(exist_ok=True)
    for name, text in seeds.items():
        (folder / name).write_text(text, encoding="utf-8")
    return Harness(
        name="fuzz_a",
        program=program,
        key_file=tmp_path / "key",
        seeds=folder,
        header_lists=(),
        pins=(),
    )


def snapshot(folder: Path) -> dict[str, bytes]:
    return {path.name: path.read_bytes() for path in folder.iterdir()}


# Covers: fuzz-memory R15
def test_empty_finds_gives_an_empty_folder_for_the_harness(
    fuzzer: Fuzzer, tmp_path: Path
) -> None:
    old = tmp_path / "finds" / "fuzz_a" / "crash-old"
    old.parent.mkdir(parents=True)
    old.write_text("x", encoding="utf-8")

    folder = fuzzer.empty_finds("fuzz_a")

    assert folder == tmp_path / "finds" / "fuzz_a"
    assert folder.is_dir()
    assert list(folder.iterdir()) == []


# Covers: fuzz-memory R10
def test_an_explore_adds_its_inputs_to_the_scratch_folder_only(
    fuzzer: Fuzzer, safe_program: Path, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, safe_program, one="a", two="q")
    corpus = tmp_path / "corpus"
    corpus.mkdir()
    (corpus / "kept").write_text("k", encoding="utf-8")
    finds = fuzzer.empty_finds("fuzz_a")
    seeds_before, corpus_before = snapshot(harness.seeds), snapshot(corpus)

    run = fuzzer.explore(harness, 3, [harness.seeds, corpus], finds)

    assert (run.status, run.find) == (0, None)
    assert run.inputs is not None
    assert tmp_path / "scratch" in run.inputs.parents
    assert any(run.inputs.iterdir())
    assert snapshot(harness.seeds) == seeds_before
    assert snapshot(corpus) == corpus_before
    assert list(finds.iterdir()) == []
    assert run.log.read_text(encoding="utf-8") != ""


# Covers: fuzz-memory R10
def test_a_replay_changes_neither_folder(
    fuzzer: Fuzzer, program: Path, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, program, one="a", two="q")
    corpus = tmp_path / "corpus"
    corpus.mkdir()
    (corpus / "kept").write_text("zzzz", encoding="utf-8")
    finds = fuzzer.empty_finds("fuzz_a")
    seeds_before, corpus_before = snapshot(harness.seeds), snapshot(corpus)

    run = fuzzer.replay(harness, [harness.seeds, corpus], finds)

    assert (run.status, run.find, run.inputs) == (0, None, None)
    assert snapshot(harness.seeds) == seeds_before
    assert snapshot(corpus) == corpus_before


# Covers: fuzz-memory R15
def test_a_replay_saves_a_find_and_names_it(
    fuzzer: Fuzzer, program: Path, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, program, ok="a", bad="BUG!")
    finds = fuzzer.empty_finds("fuzz_a")

    run = fuzzer.replay(harness, [harness.seeds], finds)

    assert run.status != 0
    assert run.find is not None
    assert run.find.startswith("crash-")
    assert (finds / run.find).read_bytes() == b"BUG!"
    assert "AddressSanitizer" in run.log.read_text(encoding="utf-8")


# Covers: fuzz-memory R5, R10
def test_an_explore_in_fork_mode_adds_its_inputs_to_the_scratch_folder(
    fuzzer: Fuzzer, safe_program: Path, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, safe_program, one="a", two="q")
    seeds_before = snapshot(harness.seeds)

    run = fuzzer.explore(harness, 3, [harness.seeds], fuzzer.empty_finds("fuzz_a"), 2)

    assert (run.status, run.find) == (0, None)
    assert run.inputs is not None
    assert any(run.inputs.iterdir())
    assert snapshot(harness.seeds) == seeds_before
    assert "-fork=2" in run.log.read_text(encoding="utf-8")


# Covers: fuzz-memory R5, R15
@pytest.mark.parametrize("processes", [1, 2])
def test_an_explore_that_meets_a_failing_input_saves_it(
    fuzzer: Fuzzer, program: Path, tmp_path: Path, processes: int
) -> None:
    harness = make_harness(tmp_path, program, bad="BUG!")
    finds = fuzzer.empty_finds("fuzz_a")

    run = fuzzer.explore(harness, 3, [harness.seeds], finds, processes)

    assert run.status != 0
    assert run.find is not None
    # In fork mode a child mutates the seed before it meets it, so the find is
    # some input the harness traps on.
    assert (finds / run.find).read_bytes().startswith(b"BUG")


# Covers: fuzz-memory R11
@pytest.mark.subprocess
def test_a_crash_during_a_merge_skips_that_input_and_writes_no_find(
    fuzzer: Fuzzer, program: Path, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, program, ok="a")
    inputs = tmp_path / "inputs"
    inputs.mkdir()
    (inputs / "bad").write_text("BUG!", encoding="utf-8")
    (inputs / "good").write_text("q", encoding="utf-8")
    finds = fuzzer.empty_finds("fuzz_a")
    store = Store(tmp_path / "store", tmp_path / "scratch")

    merged = store.merge(harness, inputs)

    assert merged.error is None
    assert merged.added == 1
    corpus = store.corpus("fuzz_a")
    assert corpus is not None
    assert [path.read_bytes() for path in corpus.iterdir()] == [b"q"]
    assert list(finds.iterdir()) == []


# Covers: fuzz-memory R18
def test_inputs_are_counted_across_folders(fuzzer: Fuzzer, tmp_path: Path) -> None:
    first = tmp_path / "first"
    second = tmp_path / "second"
    first.mkdir()
    second.mkdir()
    for name in ("a", "b"):
        (first / name).write_text(name, encoding="utf-8")
    (second / "c").write_text("c", encoding="utf-8")

    assert fuzzer.count_inputs([first, second]) == 3
