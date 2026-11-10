# Covers: console-shell R2, R7
from __future__ import annotations

from pathlib import Path

import pytest
from import_rule import imported_names, is_import_of

PACKAGE = Path(__file__).resolve().parents[2] / "tools" / "vendortree"
MODULES = sorted(PACKAGE.glob("*.py"))
CORE = {"record"}
CORE_FORBIDDEN = {"vendortree.__main__", "os", "sys", "io", "pathlib"}


def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in MODULES} >= {"__init__", "record"}


@pytest.mark.parametrize(
    "path", [p for p in MODULES if p.stem in CORE], ids=lambda p: p.stem
)
def test_core_modules_import_no_edge_and_no_io_module(path: Path) -> None:
    assert is_import_of(imported_names(path, "vendortree"), CORE_FORBIDDEN) == []
