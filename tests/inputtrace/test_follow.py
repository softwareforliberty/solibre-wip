"""The recorder follows every process and thread the program starts."""

from __future__ import annotations

import shutil
from pathlib import Path

import pytest
from inputtrace.helpers import Recorder, inputs_of

pytestmark = pytest.mark.subprocess


def _changes_with_the_file(record: Recorder, root: Path, *program: str) -> bool:
    """Tell whether the digest follows a file the program reads."""
    (root / "a").write_text("one")
    before = inputs_of(record, *program)
    (root / "a").write_text("two")
    return inputs_of(record, *program) != before


# Covers: gate-speed-3 R27
def test_a_forked_child_is_followed(record: Recorder, probe: Path, root: Path) -> None:
    program = (str(probe), "fork", "read", str(root / "a"))
    assert _changes_with_the_file(record, root, *program)


# Covers: gate-speed-3 R27
def test_a_child_of_a_child_is_followed(
    record: Recorder, probe: Path, root: Path
) -> None:
    program = (str(probe), "fork", "fork", "read", str(root / "a"))
    assert _changes_with_the_file(record, root, *program)


# Covers: gate-speed-3 R27
def test_a_thread_is_followed(record: Recorder, probe: Path, root: Path) -> None:
    program = (str(probe), "thread", "read", str(root / "a"))
    assert _changes_with_the_file(record, root, *program)


# Covers: gate-speed-3 R27
def test_a_program_it_runs_is_followed(
    record: Recorder, probe: Path, root: Path
) -> None:
    program = (str(probe), "exec", str(probe), "read", str(root / "a"))
    assert _changes_with_the_file(record, root, *program)


# Covers: gate-speed-3 R27
def test_a_program_it_runs_inside_the_root_is_an_input(
    record: Recorder, probe: Path, root: Path
) -> None:
    copy = root / "copy"
    shutil.copy(probe, copy)
    program = (str(probe), "exec", str(copy), "stat", str(root))
    before = inputs_of(record, *program)
    with copy.open("ab") as stream:
        stream.write(b"\0")
    assert inputs_of(record, *program) != before


# Covers: gate-speed-3 R27
def test_a_program_that_is_the_traced_one_is_an_input_when_inside(
    record: Recorder, probe: Path, root: Path
) -> None:
    copy = root / "copy"
    shutil.copy(probe, copy)
    before = inputs_of(record, str(copy), "stat", str(root))
    with copy.open("ab") as stream:
        stream.write(b"\0")
    assert inputs_of(record, str(copy), "stat", str(root)) != before
