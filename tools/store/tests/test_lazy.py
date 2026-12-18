"""Lazy compiles and links: key files without building what is missing."""

# Covers: lint-test-caches R27
from __future__ import annotations

import os
import time
from collections.abc import Callable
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


# Covers: waste-hunt 29 (a lazy key reused by the real compile)
@pytest.fixture
def preprocessed(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    """Log each preprocessing the stand-in compiler does.

    Its header list names a header older than any compile, as a real one
    names files that exist.
    """
    log = tmp_path / "preprocessed.log"
    monkeypatch.setenv("STUB_PRE_LOG", str(log))
    header = tmp_path / "old.h"
    header.write_text("int old;\n", encoding="utf-8")
    age(header, 60)
    monkeypatch.setenv("STUB_HEADER", str(header))
    return log


def preprocessings(log: Path) -> list[str]:
    if not log.exists():
        return []
    return log.read_text(encoding="utf-8").splitlines()


def age(path: Path, seconds: float) -> None:
    """Set a file's times the given seconds in the past."""
    when = time.time() - seconds
    os.utime(path, (when, when))


def lazy_then_aged(work: Work, unit: Path) -> None:
    """Compile a unit lazily from a source that predates the compile."""
    age(work.tmp_path / f"{unit.stem}.cc", 60)
    assert work.compile(unit, lazy=True) == 0


def test_a_real_compile_after_a_lazy_one_takes_its_key_unpreprocessed(
    work: Work, preprocessed: Path
) -> None:
    unit = work.units[0]
    lazy_then_aged(work, unit)
    key = key_in(unit)

    assert work.compile(unit) == 0

    assert preprocessings(preprocessed) == ["a.cc"]
    assert key_in(unit) == key
    assert entries.find(work.store, "objects", key) is not None
    assert not fragment(unit).startswith("ifndef")


def test_a_source_changed_since_the_lazy_compile_is_preprocessed_again(
    work: Work, preprocessed: Path
) -> None:
    unit = work.units[0]
    lazy_then_aged(work, unit)
    lazy_key = key_in(unit)
    (work.tmp_path / "a.cc").write_text("int changed;\n", encoding="utf-8")

    assert work.compile(unit) == 0

    assert preprocessings(preprocessed) == ["a.cc", "a.cc"]
    assert key_in(unit) != lazy_key


def _rewrite(header: Path) -> None:
    header.write_text("int h2;\n", encoding="utf-8")


def _remove(header: Path) -> None:
    header.unlink()


@pytest.mark.parametrize("change", [_rewrite, _remove], ids=["changed", "gone"])
def test_a_header_changed_or_gone_since_the_lazy_compile_means_preprocessing_again(
    work: Work,
    preprocessed: Path,
    monkeypatch: pytest.MonkeyPatch,
    change: Callable[[Path], None],
) -> None:
    header = work.tmp_path / "a.h"
    header.write_text("int h;\n", encoding="utf-8")
    age(header, 60)
    monkeypatch.setenv("STUB_HEADER", str(header))
    unit = work.units[0]
    lazy_then_aged(work, unit)
    change(header)

    assert work.compile(unit) == 0

    assert preprocessings(preprocessed) == ["a.cc", "a.cc"]


@pytest.mark.parametrize(
    ("options", "flags"),
    [([], ["-DOTHER"]), (["--key-text", "plugin 2"], [])],
    ids=["flags", "key text"],
)
def test_another_command_than_the_lazy_compiles_means_preprocessing_again(
    work: Work, preprocessed: Path, options: list[str], flags: list[str]
) -> None:
    unit = work.units[0]
    lazy_then_aged(work, unit)
    source = work.tmp_path / "a.cc"
    command = ["compile", "--unit", str(unit), "--deps", str(unit.with_suffix(".d"))]

    status = work.run(
        *command, *options, "--", str(work.compiler), *flags, "-c", str(source)
    )

    assert status == 0
    assert preprocessings(preprocessed) == ["a.cc", "a.cc"]


def test_a_preprocessor_variable_changed_since_means_preprocessing_again(
    work: Work, preprocessed: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    unit = work.units[0]
    lazy_then_aged(work, unit)
    monkeypatch.setenv("CPATH", "/elsewhere")

    assert work.compile(unit) == 0

    assert preprocessings(preprocessed) == ["a.cc", "a.cc"]


def test_a_second_real_compile_preprocesses_as_ever(
    work: Work, preprocessed: Path
) -> None:
    unit = work.units[0]
    lazy_then_aged(work, unit)
    assert work.compile(unit) == 0

    assert work.compile(unit) == 0

    assert preprocessings(preprocessed) == ["a.cc", "a.cc"]


@pytest.mark.parametrize("text", ["", "nonsense\n", "0" * 64 + "\n"])
def test_a_claim_that_cannot_be_read_means_preprocessing_again(
    work: Work, preprocessed: Path, text: str
) -> None:
    unit = work.units[0]
    lazy_then_aged(work, unit)
    claim = unit.with_suffix(".claim")
    assert claim.exists()
    claim.write_text(text, encoding="utf-8")

    assert work.compile(unit) == 0

    assert preprocessings(preprocessed) == ["a.cc", "a.cc"]
