from __future__ import annotations

from pathlib import Path

from import_rule import imported_names, is_import_of

PACKAGE = Path(__file__).resolve().parents[3] / "tools" / "vendortree"
RECORD = PACKAGE / "record.py"
RECORD_FORBIDDEN = {"tools.vendortree.__main__", "os", "sys", "io", "pathlib"}


def test_there_are_modules_to_check() -> None:
    assert {path.stem for path in PACKAGE.glob("*.py")} >= {"__init__", "record"}


def test_the_record_module_imports_no_edge_and_no_io_module() -> None:
    assert (
        is_import_of(imported_names(RECORD, "tools.vendortree"), RECORD_FORBIDDEN) == []
    )


def test_the_import_finder_sees_a_relative_import_of_main(tmp_path: Path) -> None:
    source = tmp_path / "m.py"
    source.write_text(
        "import os.path\nfrom . import __main__\nfrom .record import x\n",
        encoding="utf-8",
    )

    names = imported_names(source, "tools.vendortree")

    assert is_import_of(names, RECORD_FORBIDDEN) == [
        "os.path",
        "tools.vendortree.__main__",
    ]
