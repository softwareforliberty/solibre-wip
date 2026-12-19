"""The store's command line: its usage errors and the fuzz corpus commands."""

# Covers: shared-store R12
from __future__ import annotations

import re
import sys
from collections.abc import Callable, Sequence
from pathlib import Path

import pytest

from tools.store import corpora, main


def run_main(store: Path, *args: str) -> int:
    return main(["--store", str(store), *args])


@pytest.mark.parametrize(
    "args",
    [
        [],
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
    assert main(["size"]) == 2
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


def test_python_key_prints_the_key_of_the_file(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    source = tmp_path / "tool.py"
    source.write_text("x = 1  # one\n", encoding="utf-8")
    capsys.readouterr()

    assert run_main(tmp_path / "store", "python-key", str(source)) == 0

    printed = capsys.readouterr().out.strip()
    assert re.fullmatch(r"[0-9a-f]{64}", printed)
    source.write_text("x = 1\n", encoding="utf-8")
    assert run_main(tmp_path / "store", "python-key", str(source)) == 0
    assert capsys.readouterr().out.strip() == printed


def test_python_key_of_a_file_that_does_not_parse_returns_2(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    source = tmp_path / "tool.py"
    source.write_text("def (\n", encoding="utf-8")

    assert run_main(tmp_path / "store", "python-key", str(source)) == 2

    assert capsys.readouterr().err.startswith("store: ")
