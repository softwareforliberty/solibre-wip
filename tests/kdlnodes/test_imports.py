from __future__ import annotations

from pathlib import Path

import pytest
from import_rule import imported_names, is_import_of

PACKAGE = Path(__file__).resolve().parents[2] / "tools" / "kdlnodes"
MODULES = sorted(PACKAGE.glob("*.py"))
NODES_FORBIDDEN = {
    "tools.kdlnodes.parse",
    "tools.kdlnodes.__main__",
    "ckdl",
    "os",
    "sys",
    "io",
    "pathlib",
}


def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in MODULES} >= {"__init__", "nodes", "parse"}


# Covers: process-identities R3
def test_the_nodes_module_imports_no_edge_and_no_io_module() -> None:
    names = imported_names(PACKAGE / "nodes.py", "tools.kdlnodes")

    assert is_import_of(names, NODES_FORBIDDEN) == []


# Covers: process-identities R3
@pytest.mark.parametrize(
    "path", [p for p in MODULES if p.stem != "parse"], ids=lambda p: p.stem
)
def test_only_parse_imports_the_kdl_library(path: Path) -> None:
    assert is_import_of(imported_names(path, "tools.kdlnodes"), {"ckdl"}) == []


def test_the_import_finder_sees_a_relative_import_of_parse_and_main(
    tmp_path: Path,
) -> None:
    source = tmp_path / "m.py"
    source.write_text(
        "import os.path\nfrom . import parse\nfrom .__main__ import x\n"
        "from tools.kdlnodes import parse as p\nfrom ckdl import parse as q\n",
        encoding="utf-8",
    )

    names = imported_names(source, "tools.kdlnodes")

    assert is_import_of(names, NODES_FORBIDDEN) == [
        "ckdl",
        "ckdl.parse",
        "os.path",
        "tools.kdlnodes.__main__",
        "tools.kdlnodes.__main__.x",
        "tools.kdlnodes.parse",
    ]
