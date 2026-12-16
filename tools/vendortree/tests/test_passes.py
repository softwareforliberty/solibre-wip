# Covers: console-shell R7
from __future__ import annotations

from pathlib import Path

import pytest

from tools.vendortree import __main__ as vendortree
from tools.vendortree.__main__ import main
from tools.vendortree.tests.helpers import recorded_tree


def check(passes: Path, *trees: Path) -> int:
    return main(["check", "--passes", str(passes), *map(str, trees)])


def test_a_clean_tree_leaves_a_pass(tmp_path: Path) -> None:
    src = recorded_tree(tmp_path)
    passes = tmp_path / "passes"

    assert check(passes, src) == 0

    assert len(list(passes.iterdir())) == 1


def test_a_passed_tree_is_not_hashed_again(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    src = recorded_tree(tmp_path)
    passes = tmp_path / "passes"
    assert check(passes, src) == 0

    def refuse(_data: bytes) -> str:
        raise AssertionError("hashed a tree that passed unchanged")

    monkeypatch.setattr(vendortree, "_digest", refuse)

    assert check(passes, src) == 0


def test_a_file_rewritten_with_the_same_size_after_a_pass_is_caught(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    src = recorded_tree(tmp_path)
    passes = tmp_path / "passes"
    assert check(passes, src) == 0
    (src / "a.c").write_text("int b;\n", encoding="utf-8")
    capsys.readouterr()

    assert check(passes, src) == 1

    assert capsys.readouterr().out.splitlines()[0] == f"{src}/a.c: changed"


def test_a_file_added_after_a_pass_is_caught(tmp_path: Path) -> None:
    src = recorded_tree(tmp_path)
    passes = tmp_path / "passes"
    assert check(passes, src) == 0
    (src / "sub" / "new.h").write_text("x\n", encoding="utf-8")

    assert check(passes, src) == 1


def test_a_dirty_tree_leaves_no_pass(tmp_path: Path) -> None:
    src = recorded_tree(tmp_path)
    (src / "new").write_text("x\n", encoding="utf-8")
    passes = tmp_path / "passes"

    assert check(passes, src) == 1

    assert not passes.exists() or not list(passes.iterdir())


def test_a_tree_with_no_record_leaves_no_pass(tmp_path: Path) -> None:
    src = tmp_path / "src"
    src.mkdir()
    passes = tmp_path / "passes"

    assert check(passes, src) == 1

    assert not passes.exists() or not list(passes.iterdir())


def test_a_pass_covers_one_tree_only(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    first = recorded_tree(tmp_path / "a")
    second = recorded_tree(tmp_path / "b")
    passes = tmp_path / "passes"
    assert check(passes, first) == 0
    hashed: list[bytes] = []
    real = vendortree._digest

    def counting(data: bytes) -> str:
        hashed.append(data)
        return real(data)

    monkeypatch.setattr(vendortree, "_digest", counting)

    assert check(passes, second) == 0

    assert hashed


def test_passes_without_a_folder_is_a_usage_error(
    capsys: pytest.CaptureFixture[str],
) -> None:
    assert main(["check", "--passes"]) == 2
    assert capsys.readouterr().err.startswith("usage: vendortree ")
