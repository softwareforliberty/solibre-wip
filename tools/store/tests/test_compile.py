"""The store's compile command, with a stand-in compiler."""

# Covers: shared-store R17, R20, R21
from __future__ import annotations

import os
import sys
from collections.abc import Callable, Sequence
from pathlib import Path

import pytest

from tools.store import entries, main


class Unit:
    """One source, compiled through the store into a work folder."""

    def __init__(self, tmp_path: Path, compiler: Path) -> None:
        self.store = tmp_path / "store"
        self.work = tmp_path / "work"
        self.work.mkdir(exist_ok=True)
        self.compiler = compiler
        self.log = tmp_path / "compiles.log"
        self.source = tmp_path / "worker.cc"
        self.source.write_text("int worker;\n", encoding="utf-8")
        self.key_file = self.work / "worker.key"
        self.deps = self.work / "worker.d"

    def command(
        self, *flags: str, key_text: str | None = None, wrap: Sequence[str] = ()
    ) -> list[str]:
        """Return the arguments of one `compile` run."""
        extra = [] if key_text is None else ["--key-text", key_text]
        for word in wrap:
            extra += ["--wrap", word]
        return [
            "--store",
            str(self.store),
            "compile",
            "--unit",
            str(self.key_file),
            "--deps",
            str(self.deps),
            *extra,
            "--",
            str(self.compiler),
            *flags,
            "-c",
            "-o",
            "worker.o",
            str(self.source),
        ]

    def compile(
        self, *flags: str, key_text: str | None = None, wrap: Sequence[str] = ()
    ) -> int:
        return main(self.command(*flags, key_text=key_text, wrap=wrap))

    def compiles(self) -> int:
        if not self.log.exists():
            return 0
        return len(self.log.read_text(encoding="utf-8").splitlines())

    def key(self) -> str:
        return self.key_file.read_text(encoding="utf-8").strip()


@pytest.fixture
def unit(tmp_path: Path, stub_compiler: Path) -> Unit:
    return Unit(tmp_path, stub_compiler)


def test_a_miss_compiles_once_and_publishes_the_object(unit: Unit) -> None:
    assert unit.compile("-O2") == 0

    found = entries.find(unit.store, "objects", unit.key())
    assert found is not None
    assert (found / f"{unit.key()}.o").read_text(encoding="utf-8") == "int worker;\n"
    assert (found / f"{unit.key()}.gcno").exists()
    assert unit.compiles() == 1


def test_a_miss_prints_the_compile_command(
    unit: Unit, capsys: pytest.CaptureFixture[str]
) -> None:
    unit.compile("-O2")

    printed = capsys.readouterr().out.splitlines()
    assert printed == [f"{unit.compiler} -O2 -c -o worker.o {unit.source}"]


def _wrapper(tmp_path: Path) -> tuple[Path, Path]:
    """Return a wrapper that logs each run, then runs its command, and its log."""
    log = tmp_path / "wrapper.log"
    wrapper = tmp_path / "wrapper"
    wrapper.write_text(f'#!/bin/sh\necho "$1" >> {log}\nshift\nexec "$@"\n')
    wrapper.chmod(0o755)
    return wrapper, log


def test_a_wrapped_miss_compiles_through_the_wrapper_under_the_same_key(
    unit: Unit, tmp_path: Path
) -> None:
    wrapper, log = _wrapper(tmp_path)

    assert unit.compile("-O2", wrap=[str(wrapper), "slot"]) == 0
    wrapped_key = unit.key()
    assert unit.compile("-O2") == 0

    assert log.read_text(encoding="utf-8") == "slot\n"
    assert unit.compiles() == 1
    assert unit.key() == wrapped_key


def test_a_wrapped_hit_never_runs_the_wrapper(unit: Unit, tmp_path: Path) -> None:
    wrapper, log = _wrapper(tmp_path)
    unit.compile("-O2")

    assert unit.compile("-O2", wrap=[str(wrapper), "slot"]) == 0

    assert not log.exists()
    assert unit.compiles() == 1


def test_a_hit_compiles_nothing_and_prints_nothing(
    unit: Unit, capsys: pytest.CaptureFixture[str]
) -> None:
    unit.compile("-O2")
    capsys.readouterr()

    assert unit.compile("-O2") == 0

    assert unit.compiles() == 1
    assert capsys.readouterr().out == ""


def test_a_second_work_folder_hits_what_the_first_compiled(
    unit: Unit, tmp_path: Path
) -> None:
    unit.compile("-O2")
    first = unit.key()
    unit.key_file = tmp_path / "other" / "worker.key"
    unit.key_file.parent.mkdir()

    unit.compile("-O2")

    assert unit.key() == first
    assert unit.compiles() == 1


def test_the_key_file_names_the_key_and_the_fragment_names_its_entry(
    unit: Unit,
) -> None:
    unit.compile()

    entry = entries.entry_path(unit.store, "objects", unit.key())
    fragment = unit.work / "worker.entry.d"
    assert unit.key_file.read_text(encoding="utf-8") == f"{unit.key()}\n"
    assert fragment.read_text(encoding="utf-8") == f"{unit.key_file}: {entry}\n"


def test_the_header_list_is_written_for_a_miss_and_for_a_hit(unit: Unit) -> None:
    unit.compile()
    assert unit.deps.read_text(encoding="utf-8").startswith(f"{unit.key_file}:")
    unit.deps.unlink()

    unit.compile()

    assert "inc/a.h" in unit.deps.read_text(encoding="utf-8")


def test_a_compile_marks_the_object_used(unit: Unit) -> None:
    unit.compile()

    assert (unit.store / "used" / unit.key()).is_file()


def test_a_hit_marks_the_object_used_again(unit: Unit) -> None:
    unit.compile()
    stamp = unit.store / "used" / unit.key()
    old = stamp.stat().st_mtime - 1000
    os.utime(stamp, (old, old))

    unit.compile()

    assert stamp.stat().st_mtime > old + 500


def test_flags_spelled_differently_with_the_same_text_hit(unit: Unit) -> None:
    unit.compile("-O2", "-DX=1", "-I", "inc")
    first = unit.key()

    unit.compile("-O2", "-DX=2", "-Iother", "-isystem", "sys")

    assert unit.key() == first
    assert unit.compiles() == 1


def test_a_different_flag_that_changes_the_output_misses(unit: Unit) -> None:
    unit.compile("-O2")
    first = unit.key()

    unit.compile("-O0")

    assert unit.key() != first
    assert unit.compiles() == 2


def test_a_key_text_that_changed_misses(unit: Unit) -> None:
    unit.compile(key_text="plugin one")
    first = unit.key()

    unit.compile(key_text="plugin two")

    assert unit.key() != first
    assert unit.compiles() == 2


def test_a_config_file_that_cannot_be_read_is_a_usage_error(
    unit: Unit, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    missing = tmp_path / "missing.cfg"

    assert unit.compile(f"--config={missing}") == 2

    assert capsys.readouterr().err == f"store: cannot read {missing}\n"


def test_a_changed_config_file_misses(unit: Unit, tmp_path: Path) -> None:
    config = tmp_path / "native.cfg"
    config.write_text("one\n", encoding="utf-8")
    unit.compile(f"--config={config}")
    first = unit.key()

    config.write_text("two\n", encoding="utf-8")
    unit.compile(f"--config={config}")

    assert unit.key() != first


def test_a_changed_source_misses(unit: Unit) -> None:
    unit.compile()
    first = unit.key()
    unit.source.write_text("int other;\n", encoding="utf-8")

    unit.compile()

    assert unit.key() != first
    assert unit.compiles() == 2


def test_a_failed_compile_publishes_nothing_and_passes_the_status_on(
    unit: Unit, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("STUB_FAIL", "3")

    assert unit.compile() == 3

    assert not unit.key_file.exists()
    assert not (unit.store / "objects").exists()
    assert list((unit.store / "stage").iterdir()) == []


def test_objects_prints_the_object_file_of_each_unit(
    unit: Unit, capsys: pytest.CaptureFixture[str]
) -> None:
    unit.compile()
    capsys.readouterr()
    other = unit.work / "other.key"
    unit.source.write_text("int other;\n", encoding="utf-8")
    unit.key_file = other
    unit.deps = unit.work / "other.d"
    unit.compile()
    capsys.readouterr()

    status = main(
        [
            "--store",
            str(unit.store),
            "objects",
            str(unit.work / "worker.key"),
            str(other),
        ]
    )

    first = entries.entry_path(
        unit.store, "objects", (unit.work / "worker.key").read_text().strip()
    )
    second = entries.entry_path(unit.store, "objects", unit.key())
    assert status == 0
    assert capsys.readouterr().out.splitlines() == [
        str(first / f"{(unit.work / 'worker.key').read_text().strip()}.o"),
        str(second / f"{unit.key()}.o"),
    ]


def test_objects_of_a_key_with_no_entry_is_a_usage_error(
    unit: Unit, capsys: pytest.CaptureFixture[str]
) -> None:
    unit.key_file.write_text("0" * 64 + "\n", encoding="utf-8")

    status = main(["--store", str(unit.store), "objects", str(unit.key_file)])

    assert status == 2
    assert "names no object in the store" in capsys.readouterr().err


def test_objects_with_no_unit_is_a_usage_error(
    unit: Unit, capsys: pytest.CaptureFixture[str]
) -> None:
    assert main(["--store", str(unit.store), "objects"]) == 2

    assert capsys.readouterr().err.startswith("store: usage: objects")


def test_a_compiler_that_cannot_run_fails_with_127(
    unit: Unit, capsys: pytest.CaptureFixture[str]
) -> None:
    unit.compiler = unit.compiler.parent / "no-such-compiler"

    assert unit.compile() == 127

    assert "store: cannot run" in capsys.readouterr().err


@pytest.mark.parametrize(
    "arguments",
    [
        ["compile", "--deps", "d", "--", "cc"],
        ["compile", "--unit", "u.key", "--", "cc"],
        ["compile", "--unit", "u.key", "--deps", "d"],
        ["compile", "--unit", "u.key", "--deps", "d", "--"],
        ["compile", "--unit", "u", "--deps", "d", "--", "cc"],
    ],
)
def test_a_compile_missing_a_part_is_a_usage_error(
    arguments: list[str], usage_error: Callable[[Sequence[str]], None]
) -> None:
    usage_error(arguments)


@pytest.mark.subprocess
def test_two_compiles_of_one_key_at_once_compile_it_once(
    unit: Unit,
    run_twice: Callable[[Sequence[str]], tuple[int, int]],
) -> None:
    command = [sys.executable, "-m", "tools.store", *unit.command()]

    assert run_twice(command) == (0, 0)

    assert unit.compiles() == 1
    assert len(list((unit.store / "objects").glob("*/*"))) == 1
