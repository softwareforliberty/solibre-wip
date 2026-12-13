"""The recorder as a library: the inputs of a run, and their digest lines."""

from __future__ import annotations

import os
from pathlib import Path

import pytest

from tools.inputtrace import digest, library
from tools.inputtrace.tests.helpers import Recorder, inputs_of


def _digest_line(found: list[library.Input]) -> str:
    return f"inputs {digest.digest(found)}\n"


# Covers: mutation-build-reuse R4
def test_the_inputs_of_a_run_are_those_the_command_line_digests(
    record: Recorder, probe: Path, root: Path
) -> None:
    (root / "a").write_text("one")
    program = [str(probe), "read", str(root / "a"), "stat", str(root / "gone")]
    found = library.trace_inputs(program, root, dict(os.environ), 20.0)
    assert {i.access for i in found} == {
        library.Access.CONTENT,
        library.Access.PRESENCE,
    }
    assert _digest_line(found) == inputs_of(record, *program)


# Covers: mutation-build-reuse R4
def test_the_inputs_leave_out_what_lies_outside_the_root(
    probe: Path, root: Path, tmp_path: Path
) -> None:
    outside = tmp_path / "outside"
    outside.write_text("x")
    program = [str(probe), "read", str(outside)]
    found = library.trace_inputs(program, root, dict(os.environ), 20.0)
    assert str(outside) not in {i.path for i in found}


# Covers: mutation-build-reuse R4
def test_a_run_that_exits_other_than_0_is_unknown_with_its_exit(
    probe: Path, root: Path
) -> None:
    program = [str(probe), "exit", "3"]
    with pytest.raises(library.UnknownInputs) as raised:
        library.trace_inputs(program, root, dict(os.environ), 20.0)
    assert raised.value.reason == "exit 3"


# Covers: mutation-build-reuse R4
def test_a_run_past_its_limit_is_unknown(probe: Path, root: Path) -> None:
    program = [str(probe), "sleep-with-child", str(root / "pid")]
    with pytest.raises(library.UnknownInputs) as raised:
        library.trace_inputs(program, root, dict(os.environ), 2.0)
    assert raised.value.reason == "timed out"


# Covers: mutation-build-reuse R4
def test_an_untraceable_run_is_unknown_with_why(probe: Path, root: Path) -> None:
    program = [str(probe), "bad-pointer"]
    with pytest.raises(library.UnknownInputs) as raised:
        library.trace_inputs(program, root, dict(os.environ), 20.0)
    assert raised.value.reason.startswith("cannot read a path of process ")


def _inputs_of_a_tree(root: Path) -> list[library.Input]:
    (root / "a").write_text("one")
    (root / "folder").mkdir()
    (root / "folder" / "b").write_text("two")
    return [
        library.Input(library.Access.CONTENT, str(root / "a")),
        library.Input(library.Access.LISTING, str(root / "folder")),
        library.Input(library.Access.PRESENCE, str(root / "gone")),
        library.Input(library.Access.PRESENCE_LINK, str(root / "a")),
    ]


# Covers: mutation-build-reuse R3
def test_the_input_lines_equal_the_digests(root: Path) -> None:
    found = _inputs_of_a_tree(root)
    assert library.input_lines(found, library.Values()) == digest.lines(found)


# Covers: mutation-build-reuse R3
def test_a_value_is_read_once_however_many_times_it_is_asked_for(root: Path) -> None:
    found = _inputs_of_a_tree(root)
    reads: list[tuple[library.Access, str]] = []

    def counting(access: library.Access, path: str) -> str:
        reads.append((access, path))
        return digest.value(access, path)

    values = library.Values(counting)
    first = library.input_lines(found, values)
    second = library.input_lines(list(reversed(found)), values)
    assert first == second
    assert len(set(reads)) == len(reads)
    assert len(reads) == len(found)


# Covers: mutation-build-reuse R3
def test_a_value_that_cannot_be_read_is_an_error_and_is_not_kept(root: Path) -> None:
    attempts: list[str] = []

    def failing(_access: library.Access, path: str) -> str:
        attempts.append(path)
        raise digest.CannotReadError(path)

    values = library.Values(failing)
    found = [library.Input(library.Access.CONTENT, str(root / "a"))]
    for _ in range(2):
        with pytest.raises(digest.CannotReadError):
            library.input_lines(found, values)
    assert len(attempts) == 2


# Covers: mutation-build-reuse R9
def test_a_value_that_cannot_be_read_raises_the_librarys_error(root: Path) -> None:
    missing = library.Input(library.Access.LISTING, str(root / "gone"))
    with pytest.raises(library.CannotReadError):
        library.input_lines([missing], library.Values())
