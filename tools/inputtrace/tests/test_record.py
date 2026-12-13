"""The recorder on one process: what changes its digest and what doesn't."""

from __future__ import annotations

from pathlib import Path

from tools.inputtrace.tests.helpers import Recorder, inputs_of, is_digest_line


def _stat_ed_then_removed(record: Recorder, probe: Path, root: Path) -> str:
    """Record a program that stats an empty file, then remove the file."""
    (root / "a").write_text("")
    before = inputs_of(record, str(probe), "stat", str(root / "a"))
    (root / "a").unlink()
    return before


# Covers: gate-speed-3 R27
def test_it_prints_one_line_and_the_programs_output_goes_to_stderr(
    record: Recorder, probe: Path
) -> None:
    done = record(str(probe), "print", "hello")
    assert done.status == 0
    assert is_digest_line(done.stdout)
    assert "hello" in done.stderr
    assert "hello" not in done.stdout


# Covers: gate-speed-3 R27
def test_a_usage_error_is_status_2(record: Recorder) -> None:
    assert record().status == 2


# Covers: gate-speed-3 R15
def test_changing_a_file_it_read_changes_the_digest(
    record: Recorder, probe: Path, root: Path
) -> None:
    (root / "a").write_text("one")
    before = inputs_of(record, str(probe), "read", str(root / "a"))
    (root / "a").write_text("two")
    assert inputs_of(record, str(probe), "read", str(root / "a")) != before


# Covers: gate-speed-3 R15
def test_the_same_inputs_have_the_same_digest(
    record: Recorder, probe: Path, root: Path
) -> None:
    (root / "a").write_text("one")
    program = (str(probe), "read", str(root / "a"), "list", str(root))
    assert inputs_of(record, *program) == inputs_of(record, *program)


# Covers: gate-speed-3 R15
def test_adding_a_file_to_a_folder_it_listed_changes_the_digest(
    record: Recorder, probe: Path, root: Path
) -> None:
    before = inputs_of(record, str(probe), "list", str(root))
    (root / "new").write_text("")
    assert inputs_of(record, str(probe), "list", str(root)) != before


# Covers: gate-speed-3 R15
def test_removing_a_file_from_a_folder_it_listed_changes_the_digest(
    record: Recorder, probe: Path, root: Path
) -> None:
    (root / "old").write_text("")
    before = inputs_of(record, str(probe), "list", str(root))
    (root / "old").unlink()
    assert inputs_of(record, str(probe), "list", str(root)) != before


# Covers: gate-speed-3 R15
def test_adding_a_file_it_failed_to_open_changes_the_digest(
    record: Recorder, probe: Path, root: Path
) -> None:
    before = inputs_of(record, str(probe), "read", str(root / "missing"))
    (root / "missing").write_text("")
    assert inputs_of(record, str(probe), "read", str(root / "missing")) != before


# Covers: gate-speed-3 R15
def test_adding_a_file_it_only_stat_ed_changes_the_digest(
    record: Recorder, probe: Path, root: Path
) -> None:
    before = inputs_of(record, str(probe), "stat", str(root / "a"))
    (root / "a").write_text("")
    assert inputs_of(record, str(probe), "stat", str(root / "a")) != before


# Covers: gate-speed-3 R15
def test_removing_a_file_it_only_stat_ed_changes_the_digest(
    record: Recorder, probe: Path, root: Path
) -> None:
    before = _stat_ed_then_removed(record, probe, root)
    assert inputs_of(record, str(probe), "stat", str(root / "a")) != before


# Covers: gate-speed-3 R15
def test_changing_the_kind_of_a_path_it_stat_ed_changes_the_digest(
    record: Recorder, probe: Path, root: Path
) -> None:
    before = _stat_ed_then_removed(record, probe, root)
    (root / "a").mkdir()
    assert inputs_of(record, str(probe), "stat", str(root / "a")) != before


# Covers: gate-speed-3 R15
def test_changing_the_content_of_a_file_it_only_stat_ed_does_not(
    record: Recorder, probe: Path, root: Path
) -> None:
    (root / "a").write_text("one")
    before = inputs_of(record, str(probe), "stat", str(root / "a"))
    (root / "a").write_text("two")
    assert inputs_of(record, str(probe), "stat", str(root / "a")) == before


# Covers: gate-speed-3 R30
def test_a_file_outside_the_root_is_not_an_input(
    record: Recorder, probe: Path, root: Path, tmp_path: Path
) -> None:
    outside = tmp_path / "outside"
    outside.write_text("one")
    program = (str(probe), "read", str(outside), "stat", str(outside))
    before = inputs_of(record, *program)
    outside.write_text("two")
    assert inputs_of(record, *program) == before


# Covers: gate-speed-3 R15
def test_a_file_it_wrote_is_not_an_input_whatever_it_held(
    record: Recorder, probe: Path, root: Path
) -> None:
    target = str(root / "out")
    program = (str(probe), "stat", target, "write", target, "read", target)
    before = inputs_of(record, *program)
    assert inputs_of(record, *program) == before


# Covers: gate-speed-3 R30
def test_a_link_in_the_root_to_a_file_outside_makes_the_file_an_input(
    record: Recorder, probe: Path, root: Path, tmp_path: Path
) -> None:
    outside = tmp_path / "outside"
    outside.write_text("one")
    (root / "link").symlink_to(outside)
    program = (str(probe), "read", str(root / "link"))
    before = inputs_of(record, *program)
    outside.write_text("two")
    assert inputs_of(record, *program) != before


# Covers: gate-speed-3 R30
def test_a_path_that_is_a_link_differs_from_a_file_when_lstat_ed(
    record: Recorder, probe: Path, root: Path
) -> None:
    (root / "target").write_text("")
    (root / "a").write_text("")
    program = (str(probe), "lstat", str(root / "a"))
    as_file = inputs_of(record, *program)
    (root / "a").unlink()
    (root / "a").symlink_to(root / "target")
    assert inputs_of(record, *program) != as_file


# Covers: gate-speed-3 R27
def test_a_relative_path_is_joined_to_the_working_folder(
    record: Recorder, probe: Path, root: Path
) -> None:
    (root / "a").write_text("one")
    program = (str(probe), "chdir", str(root), "read", "a")
    before = inputs_of(record, *program)
    (root / "a").write_text("two")
    assert inputs_of(record, *program) != before


# Covers: gate-speed-3 R27
def test_a_path_relative_to_a_descriptor_is_joined_to_its_folder(
    record: Recorder, probe: Path, root: Path
) -> None:
    (root / "a").write_text("one")
    program = (str(probe), "at", str(root), "a")
    before = inputs_of(record, *program)
    (root / "a").write_text("two")
    assert inputs_of(record, *program) != before
