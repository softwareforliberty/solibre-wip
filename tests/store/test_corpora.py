"""The store's fuzz corpora: versions behind a link, merged by a command."""

# Covers: fuzz-memory R9, R10
from __future__ import annotations

import os
import shutil
import signal
import subprocess
import sys
import time
from collections.abc import Callable
from pathlib import Path

import pytest

from tools.store import corpora, entries, trim
from tools.store.errors import CorpusError, StoreError

# A stand-in for libFuzzer's merge: copies the files of each later folder
# that the first folder lacks into the first one, and logs its arguments.
_FAKE_MERGE = """\
import os
import shutil
import sys
import time
from collections.abc import Callable
from pathlib import Path

time.sleep(float(os.environ.get("FAKE_SLEEP", "0")))
mode = os.environ.get("FAKE_MODE")
if mode == "fail":
    sys.exit(3)
if mode == "crash":
    os.kill(os.getpid(), 11)
if mode == "hang":
    time.sleep(60)
log = os.environ.get("FAKE_LOG")
if log:
    with open(log, "a", encoding="utf-8") as handle:
        handle.write(" ".join(sys.argv[1:]) + "\\n")
args = sys.argv[1:]
at = args.index("-merge=1")
first = Path(args[at + 1])
keep = os.environ.get("FAKE_KEEP")
for other in args[at + 2 :]:
    minimising = keep is not None and Path(other).parent.name == "stage"
    for path in sorted(Path(other).iterdir()):
        if minimising and path.name not in keep.split(","):
            continue
        if not (first / path.name).exists():
            shutil.copy(path, first / path.name)
"""


@pytest.fixture
def merge_command(tmp_path: Path) -> list[str]:
    """Return the command of a fake merge, which the store adds -merge=1 to."""
    script = tmp_path / "fake_merge.py"
    script.write_text(_FAKE_MERGE, encoding="utf-8")
    return [sys.executable, str(script)]


@pytest.fixture
def command_log(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    """Return the file the fake merge logs its arguments to."""
    log = tmp_path / "log"
    monkeypatch.setenv("FAKE_LOG", str(log))
    return log


def refusing(code: int, message: str) -> Callable[..., None]:
    """Return a function that raises an OSError, to stand in for a call."""

    def refuse(*_args: object, **_kwargs: object) -> None:
        raise OSError(code, message)

    return refuse


def make_inputs(folder: Path, **files: str) -> Path:
    """Make a folder of inputs: each keyword is a file name and its text."""
    folder.mkdir(parents=True, exist_ok=True)
    for name, text in files.items():
        (folder / name).write_text(text, encoding="utf-8")
    return folder


def names(folder: Path | None) -> list[str]:
    assert folder is not None
    return sorted(path.name for path in folder.iterdir())


def test_a_harness_with_no_corpus_has_no_current_version(tmp_path: Path) -> None:
    assert corpora.current(tmp_path / "store", "fuzz_a") is None


# Covers: fuzz-memory R13
def test_the_first_merge_publishes_a_version_and_links_it(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store = tmp_path / "store"
    inputs = make_inputs(tmp_path / "in", a="1", b="2")

    done = corpora.merge(store, "fuzz_a", inputs, merge_command)

    assert (done.added, done.total, done.over) == (2, 2, False)
    link = store / "fuzz-corpus" / "fuzz_a"
    assert link.is_symlink()
    assert not link.readlink().is_absolute()
    assert link.resolve().parent == (store / "fuzz-corpus" / ".versions").resolve()
    assert names(corpora.current(store, "fuzz_a")) == ["a", "b"]


# Covers: fuzz-memory R11
def test_a_later_merge_adds_to_the_current_version_and_moves_the_link(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store = tmp_path / "store"
    corpora.merge(store, "fuzz_a", make_inputs(tmp_path / "one", a="1"), merge_command)
    first = corpora.current(store, "fuzz_a")

    done = corpora.merge(
        store, "fuzz_a", make_inputs(tmp_path / "two", a="1", c="3"), merge_command
    )

    assert (done.added, done.total) == (1, 2)
    second = corpora.current(store, "fuzz_a")
    assert second != first
    assert names(second) == ["a", "c"]
    assert first is not None
    assert names(first) == ["a"]


# Covers: fuzz-memory R11
def test_the_command_gets_merge_the_stage_then_the_inputs(
    tmp_path: Path, merge_command: list[str], command_log: Path
) -> None:
    store = tmp_path / "store"
    log = command_log
    inputs = make_inputs(tmp_path / "in", a="1")

    corpora.merge(store, "fuzz_a", inputs, [*merge_command, "-timeout=10"])

    words = log.read_text(encoding="utf-8").split()
    assert words[:2] == ["-timeout=10", "-merge=1"]
    assert Path(words[2]).parent == store / "stage"
    assert words[3] == str(inputs)


# Covers: fuzz-memory R13
def test_the_stage_is_new_whatever_the_age_of_the_version_it_copies(
    tmp_path: Path, merge_command: list[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    store = tmp_path / "store"
    corpora.merge(store, "fuzz_a", make_inputs(tmp_path / "one", a="1"), merge_command)
    old = time.time() - 10 * 24 * 3600
    version = corpora.current(store, "fuzz_a")
    assert version is not None
    os.utime(version, (old, old))
    seen = tmp_path / "seen"
    probe = tmp_path / "probe.py"
    probe.write_text(
        "import os, sys\n"
        "at = sys.argv.index('-merge=1')\n"
        f"open({str(seen)!r}, 'w').write(str(os.stat(sys.argv[at + 1]).st_mtime))\n",
        encoding="utf-8",
    )

    corpora.merge(
        store,
        "fuzz_a",
        make_inputs(tmp_path / "two", b="2"),
        [sys.executable, str(probe)],
    )

    assert float(seen.read_text(encoding="utf-8")) > time.time() - 600


def test_an_empty_inputs_folder_runs_no_command_and_publishes_nothing(
    tmp_path: Path, merge_command: list[str], command_log: Path
) -> None:
    store = tmp_path / "store"
    log = command_log
    inputs = make_inputs(tmp_path / "in")

    done = corpora.merge(store, "fuzz_a", inputs, merge_command)

    assert (done.added, done.total) == (0, 0)
    assert not log.exists()
    assert corpora.current(store, "fuzz_a") is None


# Covers: fuzz-memory R12
def test_a_corpus_kept_over_the_cap_is_still_over_when_a_run_adds_nothing(
    tmp_path: Path, merge_command: list[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    store = tmp_path / "store"
    corpora.merge(store, "fuzz_a", make_inputs(tmp_path / "one", a="1"), merge_command)
    monkeypatch.setattr(corpora, "CAP_BYTES", 0)

    done = corpora.merge(store, "fuzz_a", make_inputs(tmp_path / "none"), merge_command)

    assert (done.added, done.total, done.over) == (0, 1, True)


# Covers: fuzz-memory R11
def test_a_merge_that_adds_nothing_keeps_the_current_version(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store = tmp_path / "store"
    inputs = make_inputs(tmp_path / "in", a="1")
    corpora.merge(store, "fuzz_a", inputs, merge_command)
    before = corpora.current(store, "fuzz_a")

    done = corpora.merge(store, "fuzz_a", inputs, merge_command)

    assert (done.added, done.total) == (0, 1)
    assert corpora.current(store, "fuzz_a") == before


@pytest.mark.parametrize("name", ["", ".", "..", "a/b", ".hidden", "a.b", "a b"])
def test_a_bad_harness_name_is_refused(
    tmp_path: Path, merge_command: list[str], name: str
) -> None:
    inputs = make_inputs(tmp_path / "in", a="1")

    with pytest.raises(StoreError, match="bad harness name"):
        corpora.merge(tmp_path / "store", name, inputs, merge_command)
    with pytest.raises(StoreError, match="bad harness name"):
        corpora.current(tmp_path / "store", name)


def test_fuzz_corpora_are_outside_the_trim_and_the_size(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store = tmp_path / "store"
    corpora.merge(
        store, "fuzz_a", make_inputs(tmp_path / "in", a="x" * 4096), merge_command
    )
    old = os.stat(store / "fuzz-corpus").st_mtime - 10 * 24 * 3600
    for path in (store / "fuzz-corpus").rglob("*"):
        if not path.is_symlink():
            os.utime(path, (old, old))

    assert trim.size(store) == 0
    done = trim.trim(store, cap_gb=0)

    assert done.removed == 0
    assert names(corpora.current(store, "fuzz_a")) == ["a"]


def seeded(tmp_path: Path, command: list[str]) -> tuple[Path, Path, Path]:
    """Merge one input, then return the store, the version and a new input."""
    store = tmp_path / "store"
    corpora.merge(store, "fuzz_a", make_inputs(tmp_path / "one", a="1"), command)
    version = corpora.current(store, "fuzz_a")
    assert version is not None
    return store, version, make_inputs(tmp_path / "two", b="2")


def assert_kept(store: Path, version: Path) -> None:
    """Check a failed merge left the corpus, the versions and the stage as were."""
    assert corpora.current(store, "fuzz_a") == version
    assert names(version) == ["a"]
    assert len(names(store / "fuzz-corpus" / ".versions")) == 1
    assert list((store / "stage").iterdir()) == []


# Covers: fuzz-memory R13, R14
@pytest.mark.parametrize(
    ("mode", "reason"),
    [("fail", "exited with status 3"), ("crash", "was killed by signal 11")],
)
def test_a_command_that_fails_or_crashes_publishes_nothing(
    tmp_path: Path,
    merge_command: list[str],
    monkeypatch: pytest.MonkeyPatch,
    mode: str,
    reason: str,
) -> None:
    store, version, inputs = seeded(tmp_path, merge_command)
    monkeypatch.setenv("FAKE_MODE", mode)

    with pytest.raises(CorpusError) as caught:
        corpora.merge(store, "fuzz_a", inputs, merge_command)

    assert str(caught.value) == f"could not merge fuzz_a's corpus: the command {reason}"
    assert_kept(store, version)


# Covers: fuzz-memory R14
def test_a_command_that_does_not_exist_publishes_nothing(tmp_path: Path) -> None:
    inputs = make_inputs(tmp_path / "in", a="1")

    with pytest.raises(CorpusError, match="cannot run no-such-command-here"):
        corpora.merge(tmp_path / "store", "fuzz_a", inputs, ["no-such-command-here"])

    assert corpora.current(tmp_path / "store", "fuzz_a") is None


# Covers: fuzz-memory R14
def test_a_copy_that_fails_publishes_nothing(
    tmp_path: Path, merge_command: list[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    store, version, inputs = seeded(tmp_path, merge_command)

    monkeypatch.setattr(shutil, "copytree", refusing(28, "No space left on device"))

    with pytest.raises(CorpusError, match="No space left on device"):
        corpora.merge(store, "fuzz_a", inputs, merge_command)

    assert_kept(store, version)


# Covers: fuzz-memory R13, R14
def test_a_link_that_cannot_move_leaves_no_new_version(
    tmp_path: Path, merge_command: list[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    store, version, inputs = seeded(tmp_path, merge_command)

    monkeypatch.setattr(entries, "replace_link", refusing(30, "Read-only file system"))

    with pytest.raises(CorpusError, match="Read-only file system"):
        corpora.merge(store, "fuzz_a", inputs, merge_command)

    assert_kept(store, version)


# Covers: fuzz-memory R13, R14
@pytest.mark.subprocess
def test_a_merge_killed_by_sigterm_leaves_the_corpus_and_no_stage(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store, version, inputs = seeded(tmp_path, merge_command)
    env = {**os.environ, "FAKE_MODE": "hang"}
    command = [sys.executable, "-m", "tools.store", "--store", str(store)]
    command += ["fuzz", "merge", "fuzz_a", "--inputs", str(inputs), "--"]
    process = subprocess.Popen([*command, *merge_command], env=env)  # noqa: S603
    stage = store / "stage"
    deadline = time.monotonic() + 20
    while not (stage.is_dir() and any(stage.iterdir())):
        assert time.monotonic() < deadline
        time.sleep(0.05)

    process.send_signal(signal.SIGTERM)

    assert process.wait(timeout=20) == 143
    assert_kept(store, version)


def over_cap(
    tmp_path: Path,
    command: list[str],
    monkeypatch: pytest.MonkeyPatch,
    cap: int,
    keep: str,
) -> tuple[Path, corpora.Merged]:
    """Merge three 10-byte inputs under a cap, where a minimisation keeps some."""
    store = tmp_path / "store"
    log = tmp_path / "log"
    monkeypatch.setattr(corpora, "CAP_BYTES", cap)
    monkeypatch.setenv("FAKE_KEEP", keep)
    monkeypatch.setenv("FAKE_LOG", str(log))
    inputs = make_inputs(tmp_path / "in", a="a" * 10, b="b" * 10, c="c" * 10)
    return store, corpora.merge(store, "fuzz_a", inputs, command)


def merges_run(tmp_path: Path) -> int:
    return len((tmp_path / "log").read_text(encoding="utf-8").splitlines())


# Covers: fuzz-memory R12, Q2
def test_the_cap_is_16_mib() -> None:
    assert corpora.CAP_BYTES == 16 * 1024 * 1024


# Covers: fuzz-memory R12, Q2
def test_a_corpus_over_the_cap_is_minimised_by_a_second_merge(
    tmp_path: Path, merge_command: list[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    store, done = over_cap(tmp_path, merge_command, monkeypatch, cap=25, keep="a,b")

    assert (done.added, done.total, done.over) == (2, 2, False)
    assert names(corpora.current(store, "fuzz_a")) == ["a", "b"]
    first, second = (tmp_path / "log").read_text(encoding="utf-8").splitlines()
    stage = first.split()[1]
    assert second.split()[:1] == ["-merge=1"]
    assert second.split()[2] == stage
    assert second.split()[1] != stage
    assert list((store / "stage").iterdir()) == []


# Covers: fuzz-memory R12, Q2
def test_a_corpus_still_over_the_cap_is_kept_as_minimised_and_flagged(
    tmp_path: Path, merge_command: list[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    store, done = over_cap(tmp_path, merge_command, monkeypatch, cap=15, keep="a,b")

    assert (done.added, done.total, done.over) == (2, 2, True)
    assert names(corpora.current(store, "fuzz_a")) == ["a", "b"]


# Covers: fuzz-memory R12, Q2
def test_a_corpus_exactly_at_the_cap_is_not_minimised(
    tmp_path: Path, merge_command: list[str], monkeypatch: pytest.MonkeyPatch
) -> None:
    store, done = over_cap(tmp_path, merge_command, monkeypatch, cap=30, keep="a")

    assert (done.added, done.total, done.over) == (3, 3, False)
    assert merges_run(tmp_path) == 1
    assert names(corpora.current(store, "fuzz_a")) == ["a", "b", "c"]


HOUR = 3600


def versions(store: Path) -> list[str]:
    folder = store / "fuzz-corpus" / ".versions"
    return sorted(path.name for path in folder.iterdir() if path.is_dir())


def age(path: Path, seconds: float) -> None:
    """Set a file's or folder's modification time to that long ago."""
    then = time.time() - seconds
    os.utime(path, (then, then), follow_symlinks=False)


def two_versions(tmp_path: Path, command: list[str]) -> tuple[Path, Path, Path]:
    """Merge twice, returning the store, the superseded and the current version."""
    store = tmp_path / "store"
    corpora.merge(store, "fuzz_a", make_inputs(tmp_path / "one", a="1"), command)
    old = corpora.current(store, "fuzz_a")
    corpora.merge(store, "fuzz_a", make_inputs(tmp_path / "two", b="2"), command)
    new = corpora.current(store, "fuzz_a")
    assert old is not None
    assert new is not None
    return store, old, new


def merge_nothing(store: Path, command: list[str], tmp_path: Path) -> None:
    corpora.merge(store, "fuzz_a", make_inputs(tmp_path / "none"), command)


# Covers: fuzz-memory R9, R13
def test_the_version_a_merge_supersedes_is_marked_now(
    tmp_path: Path, merge_command: list[str]
) -> None:
    _store, old, _new = two_versions(tmp_path, merge_command)

    marker = corpora.superseded_marker(old)

    assert marker.is_file()
    assert time.time() - marker.stat().st_mtime < HOUR
    assert names(old) == ["a"]


# Covers: fuzz-memory R9
def test_a_version_superseded_over_an_hour_ago_is_discarded_by_the_next_merge(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store, old, new = two_versions(tmp_path, merge_command)
    age(corpora.superseded_marker(old), 2 * HOUR)

    merge_nothing(store, merge_command, tmp_path)

    assert versions(store) == [new.name]
    assert not corpora.superseded_marker(old).exists()


# Covers: fuzz-memory R9
def test_a_version_superseded_less_than_an_hour_ago_is_kept(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store, old, new = two_versions(tmp_path, merge_command)
    age(corpora.superseded_marker(old), HOUR - 600)
    age(old, 5 * HOUR)

    merge_nothing(store, merge_command, tmp_path)

    assert versions(store) == sorted([old.name, new.name])


# Covers: fuzz-memory R9
def test_a_never_linked_version_is_discarded_once_its_folder_is_an_hour_old(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store, _old, new = two_versions(tmp_path, merge_command)
    stray = store / "fuzz-corpus" / ".versions" / "fuzz_a.0123456789ab"
    fresh = store / "fuzz-corpus" / ".versions" / "fuzz_a.ba9876543210"
    for folder in (stray, fresh):
        folder.mkdir()
        (folder / "x").write_text("1", encoding="utf-8")
    age(stray, 2 * HOUR)
    age(fresh, 600)

    merge_nothing(store, merge_command, tmp_path)

    assert stray.name not in versions(store)
    assert fresh.name in versions(store)
    assert new.name in versions(store)


# Covers: fuzz-memory R9
def test_the_clean_up_leaves_the_current_version_and_other_harnesses(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store, old, new = two_versions(tmp_path, merge_command)
    other = store / "fuzz-corpus" / ".versions" / "fuzz_ab.0123456789ab"
    other.mkdir()
    for folder in (new, other):
        age(folder, 9 * HOUR)
    age(corpora.superseded_marker(old), 9 * HOUR)

    merge_nothing(store, merge_command, tmp_path)

    assert corpora.current(store, "fuzz_a") == new
    assert other.exists()
    assert not old.exists()


# Covers: fuzz-memory R13
@pytest.mark.subprocess
def test_two_merges_at_once_both_keep_their_inputs(
    tmp_path: Path, merge_command: list[str]
) -> None:
    store = tmp_path / "store"
    env = {**os.environ, "FAKE_SLEEP": "0.6"}
    processes = []
    for name in ("a", "b"):
        inputs = make_inputs(tmp_path / name, **{name: name})
        command = [sys.executable, "-m", "tools.store", "--store", str(store)]
        command += ["fuzz", "merge", "fuzz_a", "--inputs", str(inputs), "--"]
        processes.append(subprocess.Popen([*command, *merge_command], env=env))  # noqa: S603
        time.sleep(0.15)

    assert [process.wait(timeout=30) for process in processes] == [0, 0]

    assert names(corpora.current(store, "fuzz_a")) == ["a", "b"]
