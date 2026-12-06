"""The store edge, against a store in a temporary folder."""

from __future__ import annotations

import stat
import subprocess
import sys
from pathlib import Path

import pytest

from tools.fuzzcheck.check import Harness, Merge
from tools.fuzzcheck.core import RUN_OPTIONS, pass_texts
from tools.fuzzcheck.store import Store, StoreToolError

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
@pytest.mark.subprocess
def test_the_pass_key_is_the_same_for_the_same_inputs(
    store: Store, tmp_path: Path
) -> None:
    harness = make_harness(tmp_path, a="1", b="2")

    assert store.pass_key(harness, "2026-W49") == store.pass_key(harness, "2026-W49")


# Covers: fuzz-memory R2
@pytest.mark.subprocess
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
@pytest.mark.subprocess
def test_a_pass_with_no_record_has_no_commit(store: Store) -> None:
    assert store.passed_commit("0" * 64) is None


# Covers: fuzz-memory R3
@pytest.mark.subprocess
def test_a_recorded_pass_gives_its_commit_back(store: Store, tmp_path: Path) -> None:
    key = store.pass_key(make_harness(tmp_path, a="1"), "2026-W49")

    store.record_pass(key, "the-commit")

    assert store.passed_commit(key) == "the-commit"


# Covers: fuzz-memory R10
@pytest.mark.subprocess
def test_a_harness_with_no_corpus_has_none(store: Store) -> None:
    assert store.corpus("fuzz_a") is None


# Covers: fuzz-memory R10, R11
@pytest.mark.subprocess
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
@pytest.mark.subprocess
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
@pytest.mark.subprocess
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


# Covers: fuzz-memory R14
@pytest.mark.subprocess
def test_a_store_that_answers_with_an_error_is_an_error(store: Store) -> None:
    with pytest.raises(StoreToolError, match=r"bad harness name '\.\./x'"):
        store.corpus("../x")


class FakeStoreCommand:
    """Stands in for the store's command line: records its calls, answers fixed."""

    def __init__(self, stdout: str = "", returncode: int = 0, stderr: str = "") -> None:
        self.calls: list[list[str]] = []
        self._answer = (stdout, returncode, stderr)

    def __call__(self, arguments: list[str]) -> subprocess.CompletedProcess[str]:
        self.calls.append(arguments)
        stdout, returncode, stderr = self._answer
        return subprocess.CompletedProcess(arguments, returncode, stdout, stderr)


def faked(tmp_path: Path, command: FakeStoreCommand) -> Store:
    (tmp_path / "scratch").mkdir(exist_ok=True)
    return Store(tmp_path / "store", tmp_path / "scratch", command)


def store_arguments(tmp_path: Path, *words: str) -> list[str]:
    return ["--store", str(tmp_path / "store"), *words]


# Covers: fuzz-memory R2
def test_the_pass_key_is_asked_of_the_store_with_the_texts_and_each_seed(
    tmp_path: Path,
) -> None:
    command = FakeStoreCommand(stdout="the-key\n")
    harness = make_harness(tmp_path, a="1", b="2")

    key = faked(tmp_path, command).pass_key(harness, "2026-W49")

    texts = pass_texts("build-1", ["a", "b"], "2026-W49")
    expected = ["records", "key"]
    for text in texts:
        expected += ["--text", text]
    expected += ["--file", str(harness.seeds / "a"), "--file", str(harness.seeds / "b")]
    assert key == "the-key"
    assert command.calls == [store_arguments(tmp_path, *expected)]


# Covers: fuzz-memory R1
def test_a_key_the_store_has_no_file_for_has_no_commit(tmp_path: Path) -> None:
    command = FakeStoreCommand(stdout="\n")

    assert faked(tmp_path, command).passed_commit("k") is None
    assert command.calls == [
        store_arguments(tmp_path, "records", "file", "k", "commit")
    ]


# Covers: fuzz-memory R1
def test_the_commit_is_read_from_the_file_the_store_names(tmp_path: Path) -> None:
    found = tmp_path / "found"
    found.write_text("the-commit\n", encoding="utf-8")

    commit = faked(tmp_path, FakeStoreCommand(stdout=f"{found}\n")).passed_commit("k")

    assert commit == "the-commit"


# Covers: fuzz-memory R3
def test_a_pass_is_recorded_with_a_file_holding_the_commit(tmp_path: Path) -> None:
    command = FakeStoreCommand()

    faked(tmp_path, command).record_pass("k", "the-commit")

    commit_file = tmp_path / "scratch" / "commit"
    assert commit_file.read_text(encoding="utf-8") == "the-commit\n"
    assert command.calls == [
        store_arguments(
            tmp_path, "records", "pass", "--key", "k", "--file", str(commit_file)
        )
    ]


# Covers: fuzz-memory R10
def test_the_corpus_is_the_folder_the_store_names_or_none(tmp_path: Path) -> None:
    some = FakeStoreCommand(stdout="/store/fuzz-corpus/fuzz_a\n")
    none = FakeStoreCommand(stdout="\n")

    assert faked(tmp_path, some).corpus("fuzz_a") == Path("/store/fuzz-corpus/fuzz_a")
    assert faked(tmp_path, none).corpus("fuzz_a") is None
    assert some.calls == [store_arguments(tmp_path, "fuzz", "path", "fuzz_a")]


# Covers: fuzz-memory R11
def test_a_merge_asks_the_store_with_the_programs_command(tmp_path: Path) -> None:
    command = FakeStoreCommand(stdout="added 2 inputs 5 over 0\n")
    harness = make_harness(tmp_path)
    inputs = inputs_folder(tmp_path, one="1")

    faked(tmp_path, command).merge(harness, inputs)

    assert command.calls == [
        store_arguments(
            tmp_path,
            *["fuzz", "merge", "fuzz_a", "--inputs", str(inputs), "--"],
            str(harness.program),
            *RUN_OPTIONS,
            f"-artifact_prefix={tmp_path / 'scratch' / 'merge-'}",
        )
    ]


# Covers: fuzz-memory R12
@pytest.mark.parametrize(("flag", "over"), [("0", False), ("1", True)])
def test_a_merge_says_what_the_store_added_and_whether_it_is_over(
    tmp_path: Path, flag: str, over: bool
) -> None:
    command = FakeStoreCommand(stdout=f"added 2 inputs 5 over {flag}\n")

    merged = faked(tmp_path, command).merge(make_harness(tmp_path), tmp_path)

    assert merged == Merge(added=2, over=over, error=None)


# Covers: fuzz-memory R14
@pytest.mark.parametrize(
    "answer", ["", "added two inputs 5 over 0", "added 2 inputs 5"]
)
def test_an_answer_the_store_does_not_give_is_an_error(
    tmp_path: Path, answer: str
) -> None:
    command = FakeStoreCommand(stdout=answer)

    with pytest.raises(StoreToolError, match="unexpected answer"):
        faked(tmp_path, command).merge(make_harness(tmp_path), tmp_path)


# Covers: fuzz-memory R14
def test_a_merge_the_store_fails_gives_its_last_message_and_shows_its_output(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    stderr = "fuzzer: noise\nstore: first\nstore: could not merge fuzz_a's corpus\n"
    command = FakeStoreCommand(returncode=1, stderr=stderr)

    merged = faked(tmp_path, command).merge(make_harness(tmp_path), tmp_path)

    assert merged == Merge(added=0, over=False, error="could not merge fuzz_a's corpus")
    assert capsys.readouterr().err == stderr


# Covers: fuzz-memory R14
def test_any_other_call_the_store_fails_is_an_error_with_its_message(
    tmp_path: Path,
) -> None:
    failing = FakeStoreCommand(returncode=2, stderr="store: bad harness name 'x'\n")
    silent = FakeStoreCommand(returncode=2, stderr="Traceback\n")

    with pytest.raises(StoreToolError, match=r"^bad harness name 'x'$"):
        faked(tmp_path, failing).corpus("x")
    with pytest.raises(StoreToolError, match=r"^the store failed$"):
        faked(tmp_path, silent).corpus("x")


# Covers: fuzz-memory R14
def test_a_store_that_cannot_be_run_is_an_error(tmp_path: Path) -> None:
    def cannot_run(_arguments: list[str]) -> subprocess.CompletedProcess[str]:
        raise OSError("no python")

    store = Store(tmp_path / "store", tmp_path, cannot_run)

    with pytest.raises(StoreToolError, match="could not run the store: no python"):
        store.corpus("fuzz_a")
