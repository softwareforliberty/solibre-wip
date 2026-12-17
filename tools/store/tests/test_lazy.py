"""Lazy compiles and links: key files without building what is missing."""

# Covers: lint-test-caches R27
from __future__ import annotations

from pathlib import Path

import pytest

from tools.store import entries, main


class Work:
    """A work folder of two units and a program, built lazily or for real."""

    def __init__(self, tmp_path: Path, compiler: Path) -> None:
        self.tmp_path = tmp_path
        self.compiler = compiler
        self.log = tmp_path / "compiles.log"
        self.store = tmp_path / "store"
        self.work = tmp_path / "work"
        self.work.mkdir()
        self.units = [self.work / "a.key", self.work / "b.key"]
        self.program = self.work / "prog.key"
        self.exe = self.work / "prog"
        for unit in self.units:
            source = tmp_path / f"{unit.stem}.cc"
            source.write_text(f"int {unit.stem};\n", encoding="utf-8")

    def run(self, *args: str) -> int:
        """Run a store command on the store."""
        return main(["--store", str(self.store), *args])

    def compile(self, unit: Path, *, lazy: bool = False) -> int:
        """Compile a unit's source, lazily or for real."""
        source = self.tmp_path / f"{unit.stem}.cc"
        command = ["compile", "--unit", str(unit)]
        command += ["--deps", str(unit.with_suffix(".d"))]
        command += ["--lazy"] if lazy else []
        return self.run(*command, "--", str(self.compiler), "-c", str(source))

    def link(self, *, lazy: bool = False) -> int:
        """Link the program from both units, lazily or for real."""
        command = ["link", "--program", str(self.program), "--exe", str(self.exe)]
        command += ["--lazy"] if lazy else []
        units = [str(unit) for unit in self.units]
        return self.run(*command, "--", str(self.compiler), *units)

    def build(self, *, lazy: bool = False) -> str:
        """Compile both units and link them, and return the program's key."""
        for unit in self.units:
            assert self.compile(unit, lazy=lazy) == 0
        assert self.link(lazy=lazy) == 0
        return key_in(self.program)

    def runs(self) -> list[str]:
        """Return the compiles and links the stand-in compiler logged."""
        if not self.log.exists():
            return []
        return self.log.read_text(encoding="utf-8").splitlines()


def key_in(path: Path) -> str:
    return path.read_text(encoding="utf-8").strip()


def fragment(key_file: Path) -> str:
    entry_d = key_file.with_name(f"{key_file.stem}.entry.d")
    return entry_d.read_text(encoding="utf-8")


@pytest.fixture
def work(tmp_path: Path, stub_compiler: Path) -> Work:
    return Work(tmp_path, stub_compiler)


def test_a_lazy_build_writes_the_keys_a_real_build_would(work: Work) -> None:
    lazy = work.build(lazy=True)
    lazy_units = [key_in(unit) for unit in work.units]

    real = work.build()

    assert lazy == real
    assert lazy_units == [key_in(unit) for unit in work.units]


def test_a_lazy_build_of_missing_entries_compiles_and_links_nothing(
    work: Work,
) -> None:
    key = work.build(lazy=True)

    assert work.runs() == []
    assert entries.find(work.store, "programs", key) is None
    assert not work.exe.exists()


def test_a_lazy_key_names_its_entry_only_outside_a_lazy_make(work: Work) -> None:
    work.build(lazy=True)

    for key_file in [*work.units, work.program]:
        text = fragment(key_file)
        assert text.startswith("ifndef STORE_LAZY\n")
        assert text.endswith("endif\n")
        assert f"{key_file}: {work.store}" in text


def test_a_lazy_compile_of_a_stored_object_is_a_real_one(work: Work) -> None:
    unit = work.units[0]
    assert work.compile(unit) == 0
    real = fragment(unit)

    assert work.compile(unit, lazy=True) == 0

    assert fragment(unit) == real
    assert not real.startswith("ifndef")


def test_a_lazy_link_of_a_stored_program_is_a_real_one(work: Work) -> None:
    key = work.build()
    work.exe.unlink()

    assert work.link(lazy=True) == 0

    assert key_in(work.program) == key
    program = entries.entry_path(work.store, "programs", key) / "program"
    assert work.exe.resolve() == program.resolve()
    assert not fragment(work.program).startswith("ifndef")


def test_a_lazy_link_removes_a_link_to_another_program(work: Work) -> None:
    work.build()
    (work.tmp_path / "a.cc").write_text("int changed;\n", encoding="utf-8")

    work.build(lazy=True)

    assert not work.exe.is_symlink()
    assert not work.exe.exists()


def test_a_real_build_after_a_lazy_one_builds_what_was_missing(work: Work) -> None:
    key = work.build(lazy=True)

    assert work.build() == key

    assert len(work.runs()) == 3
    assert entries.find(work.store, "programs", key) is not None
    assert not any(fragment(unit).startswith("ifndef") for unit in work.units)


def test_forget_leaves_lazy_key_files(work: Work) -> None:
    work.build(lazy=True)
    gone = work.work / "gone.key"
    gone.write_text("dd" + "4" * 62 + "\n", encoding="utf-8")
    (work.store / "objects").mkdir(parents=True, exist_ok=True)

    assert work.run("forget", str(work.work)) == 0

    assert all(path.is_file() for path in [*work.units, work.program])
    assert not gone.exists()
