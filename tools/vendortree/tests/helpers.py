"""Small vendor trees for the tests."""

from __future__ import annotations

import os
from pathlib import Path

from tools.vendortree.__main__ import STAMP, main


def make_tree(root: Path) -> Path:
    """Make a tree of a file, a folder, a header in it, a link and a stamp."""
    src = root / "src"
    (src / "sub").mkdir(parents=True)
    (src / "a.c").write_text("int a;\n", encoding="utf-8")
    (src / "sub" / "b.h").write_text("#pragma once\n", encoding="utf-8")
    os.symlink("a.c", src / "link")
    (src / STAMP).write_text("1\n", encoding="utf-8")
    return src


def recorded_tree(root: Path) -> Path:
    """Make a tree, as make_tree does, and record its release."""
    src = make_tree(root)
    assert main(["record", str(src)]) == 0
    return src
