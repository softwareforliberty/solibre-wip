# Covers: console-shell R2, R3
from __future__ import annotations

from pathlib import Path

import pytest

from tools.vendortree.__main__ import RECORD, main
from tools.vendortree.tests.helpers import make_tree, recorded_tree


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


def test_has_record_is_0_for_a_readable_record(tmp_path: Path) -> None:
    assert main(["has-record", str(recorded_tree(tmp_path))]) == 0


def test_has_record_is_1_for_a_missing_record(tmp_path: Path) -> None:
    assert main(["has-record", str(make_tree(tmp_path))]) == 1


def test_has_record_is_1_for_a_malformed_record(tmp_path: Path) -> None:
    src = recorded_tree(tmp_path)
    (src / RECORD).write_text("not a record\n", encoding="utf-8")

    assert main(["has-record", str(src)]) == 1


@pytest.mark.parametrize(
    "argv",
    [[], ["record"], ["has-record"], ["check", "x"], ["frobnicate", "x"]],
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
