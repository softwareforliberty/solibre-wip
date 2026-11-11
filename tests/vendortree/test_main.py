# Covers: console-shell R2, R3, R7
from __future__ import annotations

import os
from pathlib import Path

import pytest

from tools.vendortree.__main__ import RECORD, STAMP, main

REMEDY = "not pristine; run 'make distclean' then 'make vendor'"


def make_tree(root: Path) -> Path:
    src = root / "src"
    (src / "sub").mkdir(parents=True)
    (src / "a.c").write_text("int a;\n", encoding="utf-8")
    (src / "sub" / "b.h").write_text("#pragma once\n", encoding="utf-8")
    os.symlink("a.c", src / "link")
    (src / STAMP).write_text("1\n", encoding="utf-8")
    return src


def recorded_tree(root: Path) -> Path:
    src = make_tree(root)
    assert main(["record", str(src)]) == 0
    return src


def test_a_recorded_tree_checks_clean(tmp_path: Path) -> None:
    src = recorded_tree(tmp_path)

    assert (src / RECORD).is_file()
    assert main(["check", str(src)]) == 0


def test_the_record_lists_every_entry_but_the_stamp_and_itself(
    tmp_path: Path,
) -> None:
    src = recorded_tree(tmp_path)

    lines = (src / RECORD).read_text(encoding="utf-8").splitlines()

    assert [line.split(" ", 3)[0::3] for line in lines] == [
        ["f", "a.c"],
        ["l", "link"],
        ["d", "sub"],
        ["f", "sub/b.h"],
    ]


def test_recording_again_gives_the_same_record(tmp_path: Path) -> None:
    src = recorded_tree(tmp_path)
    first = (src / RECORD).read_bytes()

    assert main(["record", str(src)]) == 0

    assert (src / RECORD).read_bytes() == first


def test_the_stamp_and_the_record_may_change_freely(tmp_path: Path) -> None:
    src = recorded_tree(tmp_path)
    (src / STAMP).write_text("2\n", encoding="utf-8")

    assert main(["check", str(src)]) == 0


def test_each_kind_of_difference_is_reported(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    src = recorded_tree(tmp_path)
    (src / "a.c").write_text("int b;\n", encoding="utf-8")
    (src / "sub" / "b.h").unlink()
    (src / "new").write_text("x\n", encoding="utf-8")
    capsys.readouterr()

    assert main(["check", str(src)]) == 1

    assert capsys.readouterr().out.splitlines() == [
        f"{src}/a.c: changed",
        f"{src}/new: added",
        f"{src}/sub/b.h: removed",
        f"{src}: {REMEDY}",
    ]


def test_a_changed_mode_and_a_retargeted_link_are_reported(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    src = recorded_tree(tmp_path)
    (src / "a.c").chmod(0o755)
    (src / "link").unlink()
    os.symlink("sub/b.h", src / "link")
    capsys.readouterr()

    assert main(["check", str(src)]) == 1

    assert capsys.readouterr().out.splitlines()[:2] == [
        f"{src}/a.c: changed",
        f"{src}/link: changed",
    ]


def test_has_record_is_0_for_a_readable_record(tmp_path: Path) -> None:
    assert main(["has-record", str(recorded_tree(tmp_path))]) == 0


def test_has_record_is_1_for_a_missing_record(tmp_path: Path) -> None:
    assert main(["has-record", str(make_tree(tmp_path))]) == 1


def test_has_record_is_1_for_a_malformed_record(tmp_path: Path) -> None:
    src = recorded_tree(tmp_path)
    (src / RECORD).write_text("not a record\n", encoding="utf-8")

    assert main(["has-record", str(src)]) == 1


@pytest.mark.parametrize("record", [None, "not a record\n"], ids=["missing", "bad"])
def test_a_missing_or_malformed_record_prints_only_the_remedy(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], record: str | None
) -> None:
    src = make_tree(tmp_path)
    if record is not None:
        (src / RECORD).write_text(record, encoding="utf-8")

    assert main(["check", str(src)]) == 1

    assert capsys.readouterr().out == f"{src}: no release record; run 'make vendor'\n"


def test_trees_are_checked_in_path_byte_order(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    first = recorded_tree(tmp_path / "a")
    second = recorded_tree(tmp_path / "b")
    (first / "x").write_text("x\n", encoding="utf-8")
    (second / "y").write_text("y\n", encoding="utf-8")
    capsys.readouterr()

    assert main(["check", str(second), str(first)]) == 1

    assert capsys.readouterr().out.splitlines() == [
        f"{first}/x: added",
        f"{first}: {REMEDY}",
        f"{second}/y: added",
        f"{second}: {REMEDY}",
    ]


def test_a_clean_tree_among_dirty_ones_prints_nothing(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    clean = recorded_tree(tmp_path / "a")
    dirty = recorded_tree(tmp_path / "b")
    (dirty / "y").write_text("y\n", encoding="utf-8")
    capsys.readouterr()

    assert main(["check", str(clean), str(dirty)]) == 1

    assert str(clean) not in capsys.readouterr().out


@pytest.mark.parametrize(
    "argv",
    [[], ["record"], ["has-record"], ["check"], ["frobnicate", "x"]],
    ids=["none", "record", "has-record", "check", "unknown"],
)
def test_a_usage_error_exits_2(
    argv: list[str], capsys: pytest.CaptureFixture[str]
) -> None:
    assert main(argv) == 2
    assert capsys.readouterr().err.startswith("usage: vendortree ")


@pytest.mark.parametrize("command", ["record", "has-record"])
def test_a_command_for_one_tree_refuses_two(
    command: str, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert main([command, str(tmp_path), str(tmp_path)]) == 2
    assert capsys.readouterr().err.startswith("usage: vendortree ")
