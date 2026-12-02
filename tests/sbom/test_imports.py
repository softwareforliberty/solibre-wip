# Covers: vendor-sbom R1
from __future__ import annotations

from pathlib import Path

from import_rule import imported_names, is_import_of

PACKAGE = Path(__file__).resolve().parents[2] / "tools" / "sbom"
FORBIDDEN = {"tools.sbom.__main__", "os", "sys", "io", "pathlib", "json"}


def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in PACKAGE.glob("*.py")} >= {"pins", "bom"}


def test_the_pure_modules_import_no_edge_and_no_io_module() -> None:
    for name in ("pins", "bom"):
        module = PACKAGE / f"{name}.py"
        assert is_import_of(imported_names(module, "tools.sbom"), FORBIDDEN) == []
