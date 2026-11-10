# Covers: console-shell R2, R7
from __future__ import annotations

from pathlib import Path

from import_rule import imported_names, is_import_of

PACKAGE = Path(__file__).resolve().parents[2] / "tools" / "vendortree"
RECORD = PACKAGE / "record.py"
RECORD_FORBIDDEN = {"vendortree.__main__", "os", "sys", "io", "pathlib"}


def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in PACKAGE.glob("*.py")} >= {"__init__", "record"}


def test_the_record_module_imports_no_edge_and_no_io_module() -> None:
    assert is_import_of(imported_names(RECORD, "vendortree"), RECORD_FORBIDDEN) == []
