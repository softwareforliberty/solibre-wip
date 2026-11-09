from __future__ import annotations

import ast
from pathlib import Path

import pytest

PACKAGE = Path(__file__).resolve().parents[2] / "tools" / "pathgen"
MODULES = sorted(PACKAGE.glob("*.py"))
CORE = {"tree", "render"}
CORE_FORBIDDEN = {
    "pathgen.kdl_input",
    "pathgen.__main__",
    "ckdl",
    "os",
    "sys",
    "io",
    "pathlib",
}


def imported_names(path: Path) -> set[str]:
    names: set[str] = set()
    for item in ast.walk(ast.parse(path.read_text(encoding="utf-8"))):
        if isinstance(item, ast.Import):
            names.update(alias.name for alias in item.names)
        elif isinstance(item, ast.ImportFrom):
            base = ("pathgen." if item.level else "") + (item.module or "")
            base = base.rstrip(".")
            names.add(base)
            names.update(f"{base}.{alias.name}" for alias in item.names)
    return names


def is_import_of(names: set[str], forbidden: set[str]) -> list[str]:
    return sorted(
        name
        for name in names
        if any(name == bad or name.startswith(f"{bad}.") for bad in forbidden)
    )


# Covers: filesystem-hierarchy R6, R7
def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in MODULES} >= {"__init__", "tree"}


# Covers: filesystem-hierarchy R6, R7
@pytest.mark.parametrize(
    "path", [p for p in MODULES if p.stem in CORE], ids=lambda p: p.stem
)
def test_core_modules_import_no_edge_and_no_io_module(path: Path) -> None:
    assert is_import_of(imported_names(path), CORE_FORBIDDEN) == []


# Covers: filesystem-hierarchy R7
@pytest.mark.parametrize(
    "path", [p for p in MODULES if p.stem != "kdl_input"], ids=lambda p: p.stem
)
def test_only_kdl_input_imports_the_kdl_library(path: Path) -> None:
    assert is_import_of(imported_names(path), {"ckdl"}) == []


# Covers: filesystem-hierarchy R7
def test_the_import_finder_sees_plain_relative_and_from_imports(
    tmp_path: Path,
) -> None:
    source = tmp_path / "m.py"
    source.write_text(
        "import os.path\nfrom . import kdl_input\nfrom .tree import x\n"
        "from ckdl import parse\n",
        encoding="utf-8",
    )

    names = imported_names(source)

    assert is_import_of(names, CORE_FORBIDDEN) == [
        "ckdl",
        "ckdl.parse",
        "os.path",
        "pathgen.kdl_input",
    ]
