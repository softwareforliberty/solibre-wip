from __future__ import annotations

from pathlib import Path

import pytest
from import_rule import imported_names, is_import_of

PACKAGE = Path(__file__).resolve().parents[2] / "tools" / "pathgen"
MODULES = sorted(PACKAGE.glob("*.py"))
CORE = {"tree", "render"}
CORE_FORBIDDEN = {
    "tools.kdlnodes.parse",
    "tools.pathgen.kdl_input",
    "tools.pathgen.__main__",
    "ckdl",
    "os",
    "sys",
    "io",
    "pathlib",
}


def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in MODULES} >= {"__init__", "tree"}


@pytest.mark.parametrize(
    "path", [p for p in MODULES if p.stem in CORE], ids=lambda p: p.stem
)
def test_core_modules_import_no_edge_and_no_io_module(path: Path) -> None:
    assert is_import_of(imported_names(path, "tools.pathgen"), CORE_FORBIDDEN) == []


@pytest.mark.parametrize(
    "path", [p for p in MODULES if p.stem != "kdl_input"], ids=lambda p: p.stem
)
def test_only_kdl_input_imports_the_kdl_library(path: Path) -> None:
    assert is_import_of(imported_names(path, "tools.pathgen"), {"ckdl"}) == []


def test_the_import_finder_sees_plain_relative_and_from_imports(
    tmp_path: Path,
) -> None:
    source = tmp_path / "m.py"
    source.write_text(
        "import os.path\nfrom . import __main__\nfrom .tree import x\n"
        "from ckdl import parse\nfrom tools.kdlnodes import parse as p\n",
        encoding="utf-8",
    )

    names = imported_names(source, "tools.pathgen")

    assert is_import_of(names, CORE_FORBIDDEN) == [
        "ckdl",
        "ckdl.parse",
        "os.path",
        "tools.kdlnodes.parse",
        "tools.pathgen.__main__",
    ]
