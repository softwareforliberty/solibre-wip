"""The store edge, against a store in a temporary folder."""

from __future__ import annotations

import stat
import sys
from pathlib import Path

import pytest

from tools.fuzzcheck.check import Harness
from tools.fuzzcheck.store import Store, StoreToolError

pytestmark = pytest.mark.subprocess

# A stand-in for libFuzzer's merge: copies the files of each folder after
# -merge=1's first into it, unless FAKE_FAIL is set.
_FAKE_FUZZER = """#!{python}
import os
import shutil
import sys
from pathlib import Path

if os.environ.get("FAKE_FAIL"):
    print("fuzzer: it broke", file=sys.stderr)
    sys.exit(3)
args = sys.argv[1:]
at = args.index("-merge=1")
first = Path(args[at + 1])
for other in args[at + 2 :]:
    for path in sorted(Path(other).iterdir()):
        if not (first / path.name).exists():
            shutil.copy(path, first / path.name)
"""


@pytest.fixture
def store(tmp_path: Path) -> Store:
    (tmp_path / "scratch").mkdir()
    return Store(tmp_path / "store", tmp_path / "scratch")


def make_harness(tmp_path: Path, build_key: str = "build-1", **seeds: str) -> Harness:
    seed_folder = tmp_path / "seeds"
    seed_folder.mkdir(exist_ok=True)
    for name, text in seeds.items():
        (seed_folder / name).write_text(text, encoding="utf-8")
    key_file = tmp_path / "program.key"
    key_file.write_text(build_key + "\n", encoding="utf-8")
    program = tmp_path / "fuzz_a"
    program.write_text(_FAKE_FUZZER.format(python=sys.executable), encoding="utf-8")
    program.chmod(program.stat().st_mode | stat.S_IXUSR)
    return Harness(name="fuzz_a", program=program, key_file=key_file, seeds=seed_folder)


def inputs_folder(tmp_path: Path, **files: str) -> Path:
    folder = tmp_path / "inputs"
    folder.mkdir(exist_ok=True)
    for name, text in files.items():
        (folder / name).write_text(text, encoding="utf-8")
    return folder


# Covers: fuzz-memory R2
def test_the_pass_key_is_the_same_for_the_same_inputs(
    store: Store, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, a="1", b="2")

    assert store.pass_key(harness, "2026-W49") == store.pass_key(harness, "2026-W49")


# Covers: fuzz-memory R2
@pytest.mark.parametrize("change", ["build", "week", "seed bytes", "seed name"])
def test_each_part_of_the_pass_key_changes_it(
    store: Store, tmp_path: Path, change: str
) -> None:
    harness = make_harness(tmp_path, a="1")
    before = store.pass_key(harness, "2026-W49")
    week = "2026-W49"

    if change == "build":
        harness.key_file.write_text("build-2\n", encoding="utf-8")
    elif change == "week":
        week = "2026-W50"
    elif change == "seed bytes":
        (harness.seeds / "a").write_text("changed", encoding="utf-8")
    else:
        (harness.seeds / "b").write_text("1", encoding="utf-8")

    assert store.pass_key(harness, week) != before


# Covers: fuzz-memory R1, R3
def test_a_pass_with_no_record_has_no_commit(store: Store) -> None:
    assert store.passed_commit("0" * 64) is None


# Covers: fuzz-memory R3
def test_a_recorded_pass_gives_its_commit_back(store: Store, tmp_path: Path) -> None:
    key = store.pass_key(make_harness(tmp_path, a="1"), "2026-W49")

    store.record_pass(key, "the-commit")

    assert store.passed_commit(key) == "the-commit"


# Covers: fuzz-memory R10
def test_a_harness_with_no_corpus_has_none(store: Store) -> None:
    assert store.corpus("fuzz_a") is None


# Covers: fuzz-memory R3, R10, R11, R12
def test_a_merge_adds_the_inputs_and_the_corpus_is_then_found(
    store: Store, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path)

    merged = store.merge(harness, inputs_folder(tmp_path, one="1", two="2"))

    assert (merged.added, merged.over, merged.error) == (2, False, None)
    corpus = store.corpus("fuzz_a")
    assert corpus is not None
    assert sorted(path.name for path in corpus.iterdir()) == ["one", "two"]


# Covers: fuzz-memory R14
def test_a_failed_merge_gives_the_stores_message(
    store: Store, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    harness = make_harness(tmp_path)
    monkeypatch.setenv("FAKE_FAIL", "1")

    merged = store.merge(harness, inputs_folder(tmp_path, one="1"))

    assert merged.added == 0
    assert merged.error is not None
    assert merged.error.startswith("could not merge fuzz_a's corpus: ")
    assert store.corpus("fuzz_a") is None


# Covers: fuzz-memory R14
def test_a_failed_merge_shows_the_fuzzers_output_on_stderr(
    store: Store,
    tmp_path: Path,
    capfd: pytest.CaptureFixture[str],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    harness = make_harness(tmp_path)
    monkeypatch.setenv("FAKE_FAIL", "1")

    store.merge(harness, inputs_folder(tmp_path, one="1"))

    assert "fuzzer: it broke" in capfd.readouterr().err


# Covers: fuzz-memory R22
def test_a_store_that_answers_with_an_error_is_an_error(store: Store) -> None:
    with pytest.raises(StoreToolError, match=r"bad harness name '\.\./x'"):
        store.corpus("../x")
