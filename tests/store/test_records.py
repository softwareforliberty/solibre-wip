"""The store's records: passes of test programs, kept by what they ran on."""

# Covers: shared-store R26, R35
from __future__ import annotations

import os
import shutil
import time
from pathlib import Path

import pytest

from tools.store import entries, key, main

_IMAGE = "sha256:image-one"
_COVERAGE = '{"covered": 1}\n'


class Setup:
    """A program in a store, a test data sum, and a way to run the command."""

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
        self.data = self.work / "test-data.sum"
        self.data.write_text("data one\n", encoding="utf-8")
        self.coverage = self.work / "prog.cov.json"
        self.coverage.write_text(_COVERAGE, encoding="utf-8")

    def run(self, args: list[str]) -> int:
        return main(["--store", str(self.store), *args])

    def todo(self, *programs: Path, image: str = _IMAGE) -> int:
        command = ["records", "todo", "--data", str(self.data), "--image", image]
        return self.run([*command, *map(str, programs)])

    def passed(self, program: Path | None = None) -> int:
        command = ["records", "pass", str(program or self.program)]
        command += ["--data", str(self.data), "--image", _IMAGE]
        return self.run([*command, "--file", str(self.coverage)])

    def record(self) -> str:
        """Return the key a pass of the program is recorded under."""
        text = self.program.read_text(encoding="utf-8").strip()
        return key.record_key(texts=[text, _IMAGE], files=[self.data.read_bytes()])

    def passed_beside_another(
        self, tmp_path: Path, capsys: pytest.CaptureFixture[str]
    ) -> Path:
        """Record a pass of the program and return another, with none."""
        other = tmp_path / "other.key"
        other.write_text("e" * 64 + "\n", encoding="utf-8")
        assert self.passed() == 0
        capsys.readouterr()
        return other

    def listed(
        self, capsys: pytest.CaptureFixture[str], image: str = _IMAGE
    ) -> list[str]:
        """Return what `records todo` prints for the program."""
        capsys.readouterr()
        assert self.todo(self.program, image=image) == 0
        return capsys.readouterr().out.split()


@pytest.fixture
def setup(tmp_path: Path, stub_compiler: Path) -> Setup:
    return Setup(tmp_path, stub_compiler)


def test_a_program_with_no_record_is_to_do(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.listed(capsys) == [str(setup.program)]


def test_a_program_that_passed_is_skipped(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.passed() == 0

    assert setup.listed(capsys) == []


def test_a_pass_recorded_in_one_work_volume_is_skipped_from_another(
    setup: Setup, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.passed() == 0
    other = tmp_path / "other-work"
    other.mkdir()
    shutil.copy(setup.program, other / "prog.key")
    capsys.readouterr()

    assert setup.todo(other / "prog.key") == 0

    assert capsys.readouterr().out == ""


def test_a_new_image_runs_the_program_again(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.passed() == 0

    assert setup.listed(capsys, image="sha256:image-two") == [str(setup.program)]


def test_changed_test_data_runs_the_program_again(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.passed() == 0
    setup.data.write_text("data two\n", encoding="utf-8")

    assert setup.listed(capsys) == [str(setup.program)]


def test_a_changed_program_runs_again(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.passed() == 0
    setup.program.write_text("f" * 64 + "\n", encoding="utf-8")

    assert setup.listed(capsys) == [str(setup.program)]


def test_only_the_programs_without_a_record_are_listed_in_order(
    setup: Setup, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    other = setup.passed_beside_another(tmp_path, capsys)

    assert setup.todo(other, setup.program, other) == 0

    assert capsys.readouterr().out.split() == [str(other), str(other)]


def test_the_record_holds_the_files_it_was_given(setup: Setup) -> None:
    assert setup.passed() == 0

    record = entries.entry_path(setup.store, "records", setup.record())
    assert (record / "prog.cov.json").read_text(encoding="utf-8") == _COVERAGE


def test_a_second_pass_of_the_same_program_keeps_the_first_record(
    setup: Setup,
) -> None:
    assert setup.passed() == 0
    setup.coverage.write_text("second\n", encoding="utf-8")

    assert setup.passed() == 0

    record = entries.entry_path(setup.store, "records", setup.record())
    assert (record / "prog.cov.json").read_text(encoding="utf-8") == _COVERAGE
    assert [path.name for path in record.parent.iterdir()] == [setup.record()]


def test_a_record_names_its_file(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.passed() == 0
    capsys.readouterr()

    assert setup.run(["records", "file", setup.record(), "prog.cov.json"]) == 0

    path = Path(capsys.readouterr().out.strip())
    assert path.read_text(encoding="utf-8") == _COVERAGE


def test_a_file_a_record_lacks_prints_nothing(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.passed() == 0
    capsys.readouterr()

    assert setup.run(["records", "file", setup.record(), "absent"]) == 0
    assert setup.run(["records", "file", "0" * 64, "prog.cov.json"]) == 0

    assert capsys.readouterr().out == ""


def test_a_file_name_with_a_folder_is_refused(setup: Setup) -> None:
    assert setup.run(["records", "file", setup.record(), "../x"]) == 2


def test_show_prints_each_programs_record_and_its_coverage_file(
    setup: Setup, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    other = setup.passed_beside_another(tmp_path, capsys)

    command = ["records", "show", "--data", str(setup.data), "--image", _IMAGE]
    command += ["--name", "prog.cov.json"]
    assert setup.run([*command, str(setup.program), str(other)]) == 0

    first, second = capsys.readouterr().out.splitlines()
    record = entries.entry_path(setup.store, "records", setup.record())
    assert first == f"{setup.program} {setup.record()} {record / 'prog.cov.json'}"
    assert second.startswith(f"{other} ")
    assert second.endswith(" -")
    assert second.split()[1] != setup.record()


def test_showing_a_record_marks_its_program_and_objects_used(setup: Setup) -> None:
    assert setup.passed() == 0
    unit = setup.unit.read_text(encoding="utf-8").strip()
    program = setup.program.read_text(encoding="utf-8").strip()
    old = time.time() - 7200
    for name in (unit, program):
        os.utime(setup.store / "used" / name, (old, old))

    command = ["records", "show", "--data", str(setup.data), "--image", _IMAGE]
    assert setup.run([*command, "--name", "prog.cov.json", str(setup.program)]) == 0

    assert all(_used(setup, name) > old + 3600 for name in (unit, program))


def test_a_record_can_be_made_under_a_key_of_its_own(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    report = setup.work / "coverage-c.txt"
    report.write_text("branches: 90%\n", encoding="utf-8")
    made = "7" * 64

    assert setup.run(["records", "pass", "--key", made, "--file", str(report)]) == 0
    capsys.readouterr()
    assert setup.run(["records", "file", made, "coverage-c.txt"]) == 0

    path = Path(capsys.readouterr().out.strip())
    assert path.read_text(encoding="utf-8") == "branches: 90%\n"
    assert (setup.store / "used" / made).is_file()


def _used(setup: Setup, name: str) -> float:
    return (setup.store / "used" / name).stat().st_mtime


def test_skipping_a_program_marks_its_record_program_and_objects_used(
    setup: Setup,
) -> None:
    assert setup.passed() == 0
    unit = setup.unit.read_text(encoding="utf-8").strip()
    program = setup.program.read_text(encoding="utf-8").strip()
    names = [setup.record(), unit, program]
    old = time.time() - 7200
    for name in names:
        os.utime(setup.store / "used" / name, (old, old))

    assert setup.todo(setup.program) == 0

    assert all(_used(setup, name) > old + 3600 for name in names)


def test_a_pass_marks_the_record_used(setup: Setup) -> None:
    assert setup.passed() == 0

    assert (setup.store / "used" / setup.record()).is_file()


def test_the_key_of_a_report_covers_its_texts_and_files(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    def printed(*args: str) -> str:
        capsys.readouterr()
        assert setup.run(["records", "key", *args]) == 0
        return capsys.readouterr().out.strip()

    base = printed("--text", "one", "--file", str(setup.data))

    assert base == key.record_key(texts=["one"], files=[setup.data.read_bytes()])
    assert printed("--text", "two", "--file", str(setup.data)) != base
    setup.data.write_text("changed\n", encoding="utf-8")
    assert printed("--text", "one", "--file", str(setup.data)) != base


@pytest.mark.parametrize(
    "args",
    [
        ["records"],
        ["records", "nonsense"],
        ["records", "todo", "--image", _IMAGE],
        ["records", "todo", "--data", "x"],
        ["records", "pass", "--data", "x", "--image", _IMAGE],
        ["records", "file", "onlykey"],
        ["records", "key", "--bogus", "x"],
        ["records", "key", "--text"],
        ["records", "pass", "--key", "k", "prog.key"],
        ["records", "pass", "--key", "k", "--data", "x"],
        ["records", "show", "--image", _IMAGE],
    ],
)
def test_a_misused_records_command_is_a_usage_error(
    setup: Setup, args: list[str], capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.run(args) == 2
    assert capsys.readouterr().err.startswith("store: ")


def test_a_pass_of_a_program_with_no_key_file_is_a_usage_error(
    setup: Setup, tmp_path: Path
) -> None:
    assert setup.passed(tmp_path / "missing.key") == 2


def test_a_missing_test_data_file_is_a_usage_error(setup: Setup) -> None:
    setup.data.unlink()

    assert setup.todo(setup.program) == 2
