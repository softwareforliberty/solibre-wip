"""The store's compile in record mode, with a real compiler under a logger."""

# Covers: mutation-build-reuse R5, R8, R9
from __future__ import annotations

import stat
from pathlib import Path

import pytest

from tools.store import entries, main, unit_records

IMAGE = "sha256:" + "1" * 64

_WRAPPER = """#!/bin/sh
# Logs how the real compiler was run, and fails a traced preprocess on demand.
[ "$1" = --version ] || echo "$*" >>{log}
case " $* " in
  *" -E "*"-o "*) [ -z "$FAIL_TRACED" ] || exit 1 ;;
  *) ;;
esac
exec cc "$@"
"""


class Unit:
    """One C source in a tree, compiled through the store in record mode."""

    def __init__(self, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
        self.store = tmp_path / "store"
        self.root = tmp_path / "root"
        self.root.mkdir()
        self.work = tmp_path / "work"
        self.work.mkdir()
        self.log = tmp_path / "runs.log"
        self.source = self.root / "x.c"
        self.source.write_text("int f(void) { return 1; }\n", encoding="utf-8")
        self.compiler = tmp_path / "wrapper"
        self.compiler.write_text(_WRAPPER.format(log=self.log), encoding="utf-8")
        self.compiler.chmod(self.compiler.stat().st_mode | stat.S_IXUSR)
        self.key_file = self.work / "x.key"
        monkeypatch.chdir(tmp_path)

    def compile(self, *options: str, key_text: str = "t") -> int:
        return main(
            [
                "--store",
                str(self.store),
                "compile",
                "--unit",
                str(self.key_file),
                "--deps",
                str(self.work / "x.d"),
                "--key-text",
                key_text,
                *options,
                "--",
                str(self.compiler),
                "-c",
                "-o",
                "x.o",
                str(self.source),
            ]
        )

    def record_mode(self, key_text: str = "t") -> int:
        return self.compile(
            "--image", IMAGE, "--root", str(self.root), key_text=key_text
        )

    def runs(self) -> list[str]:
        if not self.log.exists():
            return []
        return self.log.read_text(encoding="utf-8").splitlines()

    def preprocesses(self) -> int:
        return sum(" -E " in f" {run} " for run in self.runs())

    def compiles(self) -> int:
        return sum(" -E " not in f" {run} " for run in self.runs())

    def unit_entries(self) -> list[Path]:
        return sorted((self.store / "units").glob("??/*"))

    def key(self) -> str:
        return self.key_file.read_text(encoding="utf-8").strip()


@pytest.fixture
def unit(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Unit:
    return Unit(tmp_path, monkeypatch)


def test_no_record_traces_compiles_and_writes_both_records(unit: Unit) -> None:
    assert unit.record_mode() == 0

    assert entries.find(unit.store, "objects", unit.key()) is not None
    assert len(unit.unit_entries()) == 2
    assert unit.compiles() == 1
    assert (unit.work / "x.entry.d").is_file()


def test_an_object_found_by_records_runs_no_compiler(unit: Unit) -> None:
    unit.record_mode()
    first = unit.key()
    unit.key_file.unlink()
    (unit.work / "x.entry.d").unlink()
    before = unit.runs()

    assert unit.record_mode() == 0

    assert unit.runs() == before
    assert unit.key() == first
    entry = entries.entry_path(unit.store, "objects", first)
    fragment = (unit.work / "x.entry.d").read_text(encoding="utf-8")
    assert fragment == f"{unit.key_file}: {entry}\n"


def test_a_matched_record_with_no_object_runs_the_plain_path_then_records(
    unit: Unit,
) -> None:
    unit.record_mode()
    runs = len(unit.runs())

    assert unit.record_mode(key_text="other") == 0

    new = unit.runs()[runs:]
    assert len(new) == 2
    assert " -E " in f" {new[0]} "
    assert "-o" not in new[0].split()
    assert len(unit.unit_entries()) == 3
    runs = len(unit.runs())
    assert unit.record_mode(key_text="other") == 0
    assert len(unit.runs()) == runs


def test_a_trace_failure_says_so_compiles_untraced_and_records_nothing(
    unit: Unit,
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
) -> None:
    monkeypatch.setenv("FAIL_TRACED", "1")

    assert unit.record_mode() == 0

    assert capsys.readouterr().err.startswith(
        f"store: no unit record for {unit.key_file}: "
    )
    assert entries.find(unit.store, "objects", unit.key()) is not None
    assert unit.unit_entries() == []


def test_a_failed_compile_records_nothing(unit: Unit) -> None:
    unit.source.write_text("int f(void) { return ; }}\n", encoding="utf-8")

    assert unit.record_mode() != 0

    assert unit.unit_entries() == []


def test_without_the_options_nothing_is_recorded(unit: Unit) -> None:
    assert unit.compile() == 0

    assert not (unit.store / "units").exists()


@pytest.mark.parametrize("option", ["--image", "--root"])
def test_one_of_the_two_options_alone_is_a_usage_error(
    unit: Unit, option: str, capsys: pytest.CaptureFixture[str]
) -> None:
    assert unit.compile(option, IMAGE) == 2

    assert capsys.readouterr().err.startswith("store: ")


# Covers: mutation-build-reuse R11
def test_a_record_another_writer_published_first_gets_no_object_record(
    unit: Unit, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setattr(unit_records, "record", lambda *_args: False)

    assert unit.record_mode() == 0

    assert unit.unit_entries() == []
    assert entries.find(unit.store, "objects", unit.key()) is not None


def _key_of(unit: Unit, *options: str) -> str:
    unit.key_file.unlink(missing_ok=True)
    assert unit.compile(*options) == 0
    return unit.key()


# Covers: mutation-build-reuse R5
def test_record_mode_makes_the_object_key_that_plain_mode_makes(unit: Unit) -> None:
    plain = _key_of(unit)

    assert _key_of(unit, "--image", IMAGE, "--root", str(unit.root)) == plain
    assert len(unit.unit_entries()) == 2


# Covers: mutation-build-reuse R5
def test_a_matched_record_with_no_object_makes_the_plain_mode_key(unit: Unit) -> None:
    unit.record_mode()
    unit.key_file.unlink()
    assert unit.compile(key_text="o") == 0
    plain = unit.key()
    unit.key_file.unlink()

    assert unit.record_mode(key_text="o") == 0

    assert unit.key() == plain


# Covers: mutation-build-reuse R5
def test_a_trace_failure_makes_the_plain_mode_key(
    unit: Unit, monkeypatch: pytest.MonkeyPatch
) -> None:
    plain = _key_of(unit)
    monkeypatch.setenv("FAIL_TRACED", "1")

    assert _key_of(unit, "--image", IMAGE, "--root", str(unit.root)) == plain
