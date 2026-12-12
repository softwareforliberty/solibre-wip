"""The store's take command: put a program of the store in place."""

# Covers: mutation-build-reuse R9, R10
from __future__ import annotations

import os
import time
from pathlib import Path

import pytest

from tools.store import entries, main, plans

_OLD = time.time() - 7200


class Built:
    """A program of one unit, linked into a store, and where it can be taken."""

    def __init__(self, tmp_path: Path, compiler: Path) -> None:
        self.store = tmp_path / "store"
        self.work = tmp_path / "work"
        self.work.mkdir()
        source = tmp_path / "a.cc"
        source.write_text("int a;\n", encoding="utf-8")
        self.unit = self.work / "a.key"
        compile_ = ["compile", "--unit", str(self.unit)]
        compile_ += ["--deps", str(self.work / "a.d"), "--", str(compiler)]
        assert self.run([*compile_, "-c", str(source)]) == 0
        self.program = self.work / "prog.key"
        link = ["link", "--program", str(self.program), "--exe"]
        link += [str(self.work / "prog"), "--", str(compiler), str(self.unit)]
        assert self.run(link) == 0
        self.unit_key = _text(self.unit)
        self.key = _text(self.program)

    def run(self, args: list[str]) -> int:
        return main(["--store", str(self.store), *args])

    def age_marks(self) -> None:
        """Make every mark of use old, so a new mark shows."""
        for name in (self.unit_key, self.key):
            os.utime(self.store / entries.USED / name, (_OLD, _OLD))

    def used(self, name: str) -> float:
        return (self.store / entries.USED / name).stat().st_mtime


def _text(path: Path) -> str:
    return path.read_text(encoding="utf-8").strip()


@pytest.fixture
def built(tmp_path: Path, stub_compiler: Path) -> Built:
    return Built(tmp_path, stub_compiler)


def test_take_links_the_exe_to_the_programs_file(built: Built, tmp_path: Path) -> None:
    exe = tmp_path / "taken" / "deeper" / "prog"

    assert plans.take(built.store, built.key, exe) is True

    entry = entries.find(built.store, "programs", built.key)
    assert entry is not None
    assert exe.is_symlink()
    assert exe.resolve() == (entry / "program").resolve()


def test_take_marks_the_program_and_its_objects_used(
    built: Built, tmp_path: Path
) -> None:
    built.age_marks()

    plans.take(built.store, built.key, tmp_path / "prog")

    assert built.used(built.key) > _OLD + 3600
    assert built.used(built.unit_key) > _OLD + 3600


def test_take_of_a_program_the_store_lacks_is_false_and_links_nothing(
    built: Built, tmp_path: Path
) -> None:
    exe = tmp_path / "prog"

    assert plans.take(built.store, "0" * 64, exe) is False

    assert not exe.is_symlink()


def test_take_of_a_key_that_is_not_a_key_is_false_and_links_nothing(
    built: Built, tmp_path: Path
) -> None:
    exe = tmp_path / "prog"

    assert plans.take(built.store, "../../elsewhere", exe) is False

    assert not exe.is_symlink()


def test_the_command_takes_a_program(built: Built, tmp_path: Path) -> None:
    exe = tmp_path / "out" / "prog"

    status = built.run(["take", "--program-key", built.key, "--exe", str(exe)])

    assert status == 0
    assert exe.read_text(encoding="utf-8") == "int a;\n"


def test_the_command_exits_1_when_the_program_is_gone(
    built: Built, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    missing = "0" * 64

    status = built.run(["take", "--program-key", missing, "--exe", str(tmp_path / "p")])

    assert status == 1
    assert capsys.readouterr().err == f"store: no program {missing}\n"


@pytest.mark.parametrize(
    "arguments",
    [
        ["take"],
        ["take", "--program-key", "a" * 64],
        ["take", "--exe", "x"],
        ["take", "--program-key", "a" * 64, "--exe", "x", "extra"],
        ["take", "--program-key", "a" * 64, "--exe", "x", "--exe", "y"],
    ],
)
def test_the_command_without_exactly_its_two_options_is_a_usage_error(
    built: Built, capsys: pytest.CaptureFixture[str], arguments: list[str]
) -> None:
    assert built.run(arguments) == 2
    assert capsys.readouterr().err.startswith("store: usage: take")
