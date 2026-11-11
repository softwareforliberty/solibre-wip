from __future__ import annotations

from pathlib import Path

import pytest
from import_rule import imported_names, is_import_of

PACKAGE = Path(__file__).resolve().parents[2] / "tools" / "identgen"
MODULES = sorted(PACKAGE.glob("*.py"))
CORE_FORBIDDEN = {
    "tools.kdlnodes.parse",
    "tools.identgen.__main__",
    "ckdl",
    "os",
    "sys",
    "io",
    "pathlib",
}


def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in MODULES} >= {"__init__", "identities"}


# Covers: process-identities R3
def test_the_core_imports_no_edge_and_no_io_module() -> None:
    names = imported_names(PACKAGE / "identities.py", "tools.identgen")

    assert is_import_of(names, CORE_FORBIDDEN) == []


# Covers: process-identities R3
@pytest.mark.parametrize("path", MODULES, ids=lambda p: p.stem)
def test_no_module_imports_the_kdl_library(path: Path) -> None:
    assert is_import_of(imported_names(path, "tools.identgen"), {"ckdl"}) == []


def test_the_import_finder_sees_a_relative_import_of_main_and_parse(
    tmp_path: Path,
) -> None:
    source = tmp_path / "m.py"
    source.write_text(
        "import os.path\nfrom . import __main__\nfrom .identities import x\n"
        "from ckdl import parse\nfrom tools.kdlnodes import parse as p\n",
        encoding="utf-8",
    )

    names = imported_names(source, "tools.identgen")

    assert is_import_of(names, CORE_FORBIDDEN) == [
        "ckdl",
        "ckdl.parse",
        "os.path",
        "tools.identgen.__main__",
        "tools.kdlnodes.parse",
    ]
