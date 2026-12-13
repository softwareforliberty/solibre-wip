"""The store's notes command: links to a program's coverage notes."""

# Covers: shared-store R23
from __future__ import annotations

from pathlib import Path

import pytest

from tools.store import entries, main


class Built:
    """A program of two objects, linked through the store."""

    def __init__(self, tmp_path: Path, compiler: Path) -> None:
        self.store = tmp_path / "store"
        self.work = tmp_path / "work"
        self.work.mkdir()
        self.units = [self.compile(tmp_path, compiler, name) for name in ("a", "b")]
        self.key_file = self.work / "prog.key"
        link = ["--store", str(self.store), "link", "--program", str(self.key_file)]
        link += ["--exe", str(self.work / "prog"), "--", str(compiler)]
        assert main([*link, *map(str, self.units)]) == 0

    def compile(self, tmp_path: Path, compiler: Path, name: str) -> Path:
        """Compile one source into the store and return its key file."""
        source = tmp_path / f"{name}.cc"
        source.write_text(f"int {name};\n", encoding="utf-8")
        unit = self.work / f"{name}.key"
        command = ["--store", str(self.store), "compile", "--unit", str(unit)]
        command += ["--deps", str(self.work / f"{name}.d"), "--"]
        assert main([*command, str(compiler), "-c", str(source)]) == 0
        return unit

    def key(self, index: int) -> str:
        return self.units[index].read_text(encoding="utf-8").strip()


@pytest.fixture
def program(tmp_path: Path, stub_compiler: Path) -> Built:
    return Built(tmp_path, stub_compiler)


def notes(program: Built, folder: Path) -> int:
    command = ["--store", str(program.store), "notes"]
    command += ["--program", str(program.key_file), "--into", str(folder)]
    return main(command)


def test_each_object_of_the_program_gets_a_link_to_its_notes(
    program: Built, tmp_path: Path
) -> None:
    folder = tmp_path / "run"

    assert notes(program, folder) == 0

    for index in range(2):
        key = program.key(index)
        entry = entries.entry_path(program.store, "objects", key)
        link = folder / f"{key}.gcno"
        assert link.is_symlink()
        assert link.resolve() == (entry / f"{key}.gcno").resolve()


def test_notes_again_replaces_the_links(program: Built, tmp_path: Path) -> None:
    folder = tmp_path / "run"
    notes(program, folder)

    assert notes(program, folder) == 0

    assert len(list(folder.iterdir())) == 2


def test_an_object_built_without_coverage_has_no_link(
    program: Built, tmp_path: Path
) -> None:
    key = program.key(0)
    entry = entries.entry_path(program.store, "objects", key)
    (entry / f"{key}.gcno").unlink()
    folder = tmp_path / "run"

    assert notes(program, folder) == 0

    assert [path.name for path in folder.iterdir()] == [f"{program.key(1)}.gcno"]


def test_a_program_the_store_lacks_is_a_usage_error(
    program: Built, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    program.key_file.write_text("0" * 64 + "\n", encoding="utf-8")

    assert notes(program, tmp_path / "run") == 2

    assert capsys.readouterr().err.startswith("store: ")
