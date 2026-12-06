"""The store's command line: its lock command and its usage errors."""

# Covers: shared-store R12
from __future__ import annotations

import sys
from collections.abc import Callable, Sequence
from pathlib import Path

import pytest

from tools.store import corpora, main


def run_main(store: Path, *args: str) -> int:
    return main(["--store", str(store), *args])


def test_lock_passes_the_commands_status_through(tmp_path: Path) -> None:
    assert run_main(tmp_path, "lock", "n", "--", "sh", "-c", "exit 3") == 3


def test_lock_runs_the_command_and_makes_its_lock_file(tmp_path: Path) -> None:
    marker = tmp_path / "ran"

    status = run_main(tmp_path, "lock", "n", "--", "touch", str(marker))

    assert status == 0
    assert marker.exists()
    assert (tmp_path / "locks" / "n").is_file()


def test_lock_fails_with_127_for_a_command_that_does_not_exist(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert run_main(tmp_path, "lock", "n", "--", "no-such-command-here") == 127
    assert capsys.readouterr().err == "store: cannot run no-such-command-here\n"


# Covers: audit-fixes R4
@pytest.mark.subprocess
def test_two_locks_of_one_name_run_their_commands_one_after_the_other(
    tmp_path: Path, run_staggered: Callable[[Sequence[str]], tuple[int, int]]
) -> None:
    log = tmp_path / "log"
    script = f"echo start >>{log}; sleep 0.4; echo end >>{log}"
    command = [sys.executable, "-m", "tools.store", "--store", str(tmp_path)]
    command += ["lock", "n", "--", "sh", "-c", script]

    assert run_staggered(command) == (0, 0)

    assert log.read_text(encoding="utf-8").split() == ["start", "end"] * 2


@pytest.mark.parametrize(
    "args",
    [
        [],
        ["lock"],
        ["lock", "n"],
        ["lock", "n", "--"],
        ["lock", "n", "echo"],
        ["lock", "a/b", "--", "true"],
        ["no-such-command"],
    ],
)
def test_misuse_prints_the_message_and_returns_2(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], args: list[str]
) -> None:
    assert run_main(tmp_path, *args) == 2
    assert capsys.readouterr().err.startswith("store: ")


def test_a_missing_store_option_returns_2(
    capsys: pytest.CaptureFixture[str],
) -> None:
    assert main(["lock", "n", "--", "true"]) == 2
    assert capsys.readouterr().err == "store: usage: --store <dir> <command>\n"


# Covers: fuzz-memory R9, R10, R11
def test_fuzz_path_prints_nothing_for_a_harness_with_no_corpus(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert run_main(tmp_path, "fuzz", "path", "fuzz_a") == 0
    assert capsys.readouterr().out == ""


# Covers: fuzz-memory R9, R10, R11
def test_fuzz_merge_prints_what_it_added_and_fuzz_path_the_version(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    store = tmp_path / "store"
    inputs = tmp_path / "in"
    inputs.mkdir()
    (inputs / "a").write_text("1", encoding="utf-8")
    (inputs / "b").write_text("2", encoding="utf-8")
    copy = (
        "import pathlib, shutil, sys\n"
        "for each in pathlib.Path(sys.argv[-1]).iterdir():\n"
        "    shutil.copy(each, sys.argv[-2])\n"
    )
    command = [sys.executable, "-c", copy]

    status = run_main(
        store, "fuzz", "merge", "fuzz_a", "--inputs", str(inputs), "--", *command
    )

    assert status == 0
    assert capsys.readouterr().out == "added 2 inputs 2 over 0\n"
    assert run_main(store, "fuzz", "path", "fuzz_a") == 0
    folder = Path(capsys.readouterr().out.strip())
    assert folder.parent == (store / "fuzz-corpus" / ".versions").resolve()
    assert sorted(path.name for path in folder.iterdir()) == ["a", "b"]


# Covers: fuzz-memory R11
def test_fuzz_merge_sends_the_commands_output_to_stderr(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    inputs = tmp_path / "in"
    inputs.mkdir()
    (inputs / "a").write_text("1", encoding="utf-8")

    run_main(
        tmp_path / "store",
        "fuzz", "merge", "fuzz_a", "--inputs", str(inputs), "--",
        sys.executable, "-c", "print('merging')",
    )  # fmt: skip

    seen = capsys.readouterr()
    assert "merging" in seen.err
    assert "merging" not in seen.out


# Covers: fuzz-memory R9, R11
@pytest.mark.parametrize(
    "args",
    [
        ["fuzz"],
        ["fuzz", "path"],
        ["fuzz", "path", "a", "b"],
        ["fuzz", "path", "a/b"],
        ["fuzz", "merge", "fuzz_a"],
        ["fuzz", "merge", "fuzz_a", "--inputs", "x"],
        ["fuzz", "merge", "fuzz_a", "--", "true"],
        ["fuzz", "merge", "a/b", "--inputs", "x", "--", "true"],
        ["fuzz", "other"],
    ],
)
def test_fuzz_misuse_is_a_usage_error(
    usage_error: Callable[[Sequence[str]], None], args: list[str]
) -> None:
    usage_error(args)


# Covers: fuzz-memory R14
def test_a_failed_fuzz_merge_returns_1_with_the_reason(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    inputs = tmp_path / "in"
    inputs.mkdir()
    (inputs / "a").write_text("1", encoding="utf-8")

    status = run_main(
        tmp_path / "store",
        "fuzz", "merge", "fuzz_a", "--inputs", str(inputs), "--",
        sys.executable, "-c", "raise SystemExit(4)",
    )  # fmt: skip

    assert status == 1
    assert capsys.readouterr().err == (
        "store: could not merge fuzz_a's corpus: the command exited with status 4\n"
    )


# Covers: fuzz-memory R12
def test_fuzz_merge_prints_over_1_for_a_corpus_still_over_the_cap(
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setattr(corpora, "CAP_BYTES", 1)
    inputs = tmp_path / "in"
    inputs.mkdir()
    (inputs / "a").write_text("12", encoding="utf-8")
    copy = (
        "import pathlib, shutil, sys\n"
        "for each in pathlib.Path(sys.argv[-1]).iterdir():\n"
        "    shutil.copy(each, sys.argv[-2])\n"
    )

    status = run_main(
        tmp_path / "store",
        "fuzz", "merge", "fuzz_a", "--inputs", str(inputs), "--",
        sys.executable, "-c", copy,
    )  # fmt: skip

    assert status == 0
    assert capsys.readouterr().out == "added 1 inputs 1 over 1\n"
