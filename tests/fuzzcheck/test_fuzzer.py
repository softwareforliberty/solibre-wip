"""The fuzzer edge, against real libFuzzer and a tiny harness."""

from __future__ import annotations

import shutil
import subprocess
import time
from pathlib import Path

import pytest

from tools.fuzzcheck.check import Harness
from tools.fuzzcheck.fuzzer import Fuzzer
from tools.fuzzcheck.store import Store

pytestmark = pytest.mark.subprocess

# A harness with a branch for each of the first bytes, so a run finds new
# coverage at once, that traps on an input starting `BUG`.
_HARNESS = """
#include <cstddef>
#include <cstdint>
#include <cstdlib>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
#ifndef SAFE
  if (size >= 3 && data[0] == 'B' && data[1] == 'U' && data[2] == 'G') {
    std::abort();
  }
#endif
  int found = 0;
  for (size_t i = 0; i < size && i < 4; ++i) {
    if (data[i] > 'm') ++found;
    if (data[i] % 7 == 0) found += 2;
  }
  return found < 0;
}
"""


def _compile(folder: Path, name: str, *flags: str) -> Path:
    source = folder / "harness.cc"
    source.write_text(_HARNESS, encoding="utf-8")
    built = folder / name
    subprocess.run(  # noqa: S603 - a fixed compiler command
        ["clang++-18", "-fsanitize=fuzzer,address", *flags, "-o", built, source],  # noqa: S607
        check=True,
    )
    return built


@pytest.fixture(scope="module")
def program(tmp_path_factory: pytest.TempPathFactory) -> Path:
    """Compile the tiny harness once, with libFuzzer and AddressSanitizer."""
    return _compile(tmp_path_factory.mktemp("crashing"), "harness")


@pytest.fixture(scope="module")
def safe_program(tmp_path_factory: pytest.TempPathFactory) -> Path:
    """Compile the same harness without its crash, which a search would find."""
    return _compile(tmp_path_factory.mktemp("safe"), "harness", "-DSAFE")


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
        name="fuzz_a", program=program, key_file=tmp_path / "key", seeds=folder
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


# Covers: fuzz-memory R10, Q1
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


# Covers: fuzz-memory R10, Q1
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


# Covers: fuzz-memory R15
def test_an_explore_that_meets_a_failing_input_saves_it(
    fuzzer: Fuzzer, program: Path, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, program, bad="BUG!")
    finds = fuzzer.empty_finds("fuzz_a")

    run = fuzzer.explore(harness, 3, [harness.seeds], finds)

    assert run.status != 0
    assert run.find is not None
    assert (finds / run.find).read_bytes() == b"BUG!"


# Covers: fuzz-memory R11
def test_a_crash_during_a_merge_adds_nothing_and_writes_no_find(
    fuzzer: Fuzzer, program: Path, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, program, ok="a")
    inputs = tmp_path / "inputs"
    inputs.mkdir()
    (inputs / "bad").write_text("BUG!", encoding="utf-8")
    finds = fuzzer.empty_finds("fuzz_a")
    store = Store(tmp_path / "store", tmp_path / "scratch")

    merged = store.merge(harness, inputs)

    assert merged.error is None
    assert merged.added == 0
    assert store.corpus("fuzz_a") is None
    assert list(finds.iterdir()) == []


# Covers: fuzz-memory Q1
def test_sixteen_replays_of_small_corpora_take_a_few_seconds(
    fuzzer: Fuzzer, program: Path, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, program, **{f"s{n}": f"in{n}" for n in range(20)})
    corpus = tmp_path / "corpus"
    shutil.copytree(harness.seeds, corpus)
    finds = fuzzer.empty_finds("fuzz_a")

    started = time.monotonic()
    for _ in range(16):
        run = fuzzer.replay(harness, [harness.seeds, corpus], finds)
        assert run.status == 0

    assert time.monotonic() - started < 60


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
