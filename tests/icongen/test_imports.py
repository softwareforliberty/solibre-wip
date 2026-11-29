from __future__ import annotations

from pathlib import Path

import pytest
from import_rule import imported_names, is_import_of

PACKAGE = Path(__file__).resolve().parents[2] / "tools" / "icongen"
MODULES = sorted(PACKAGE.glob("*.py"))
# Only the command line touches files, arguments and the console.
EDGE_ONLY = {"os", "sys", "io", "pathlib", "tools.icongen.__main__"}


def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in MODULES} >= {"__init__", "__main__", "pam"}


@pytest.mark.parametrize(
    "path", [p for p in MODULES if p.stem != "__main__"], ids=lambda p: p.stem
)
def test_only_the_command_line_imports_an_edge_module(path: Path) -> None:
    assert is_import_of(imported_names(path, "tools.icongen"), EDGE_ONLY) == []
