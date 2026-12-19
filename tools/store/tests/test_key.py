"""The store's keys: what each one covers, and what it leaves out."""

# Covers: shared-store R17, R18, R19
# Covers: mutation-build-reuse R2, R6
# Covers: mutation-speed R2
from __future__ import annotations

import re

import pytest

from tools.store import build_key, key_args, object_key, program_key, record_key
from tools.store.key import (
    python_key,
    unit_object_key,
    unit_record_child_key,
    unit_record_key,
    without_outputs,
)

COMPILER = "clang 18 abc123"
ARGS = ["-O2", "--coverage", "-c", "src/worker.cc"]


def an_object(**changes: object) -> str:
    fields: dict[str, object] = {
        "preprocessed": b"int main() { return 0; }\n",
        "args": ARGS,
        "configs": [b"-DX=1\n"],
        "cwd": "/os",
        "compiler": COMPILER,
    }
    fields.update(changes)
    return object_key(**fields)  # type: ignore[arg-type]


def a_program(**changes: object) -> str:
    fields: dict[str, object] = {
        "objects": ["a" * 64, "b" * 64],
        "args": ["-lm"],
        "libraries": ["c" * 64],
        "compiler": COMPILER,
        "linker": "",
    }
    fields.update(changes)
    return program_key(**fields)  # type: ignore[arg-type]


def a_build(**changes: object) -> str:
    fields: dict[str, object] = {
        "command": "make install",
        "inputs": [b"get.sh", b"build.mk"],
        "texts": ["a"],
        "tools": ["make 4.3 abc"],
        "afters": ["d" * 64],
    }
    fields.update(changes)
    return build_key(**fields)  # type: ignore[arg-type]


def a_record(**changes: object) -> str:
    fields: dict[str, object] = {"texts": ["x"], "files": [b"data"]}
    fields.update(changes)
    return record_key(**fields)  # type: ignore[arg-type]


def test_a_key_is_64_lowercase_hex_digits() -> None:
    for key in (an_object(), a_program(), a_build(), a_record()):
        assert re.fullmatch("[0-9a-f]{64}", key)


def test_equal_inputs_make_equal_keys() -> None:
    assert an_object() == an_object()
    assert a_program() == a_program()
    assert a_build() == a_build()
    assert a_record() == a_record()


def test_the_four_kinds_never_share_a_key() -> None:
    assert len({an_object(), a_program(), a_build(), a_record()}) == 4


@pytest.mark.parametrize(
    "change",
    [
        {"preprocessed": b"int main() { return 1; }\n"},
        {"args": ["-O0", "--coverage", "-c", "src/worker.cc"]},
        {"args": [*ARGS, "-fsanitize=address"]},
        {"configs": [b"-DX=2\n"]},
        {"configs": []},
        {"cwd": "/elsewhere"},
        {"compiler": "clang 19 def"},
    ],
)
def test_each_input_of_an_object_changes_its_key(change: dict[str, object]) -> None:
    assert an_object(**change) != an_object()


@pytest.mark.parametrize(
    "change",
    [
        {"objects": ["b" * 64, "a" * 64]},
        {"objects": ["a" * 64]},
        {"args": ["-lz"]},
        {"libraries": ["e" * 64]},
        {"compiler": "clang 19 def"},
        {"linker": "lld 18 abc"},
    ],
)
def test_each_input_of_a_program_changes_its_key(change: dict[str, object]) -> None:
    assert a_program(**change) != a_program()


@pytest.mark.parametrize(
    "change",
    [
        {"command": "make install V=1"},
        {"inputs": [b"get.sh", b"build.mk changed"]},
        {"inputs": [b"build.mk", b"get.sh"]},
        {"texts": ["b"]},
        {"tools": ["make 4.4 def"]},
        {"afters": ["e" * 64]},
        {"afters": []},
    ],
)
def test_each_input_of_a_build_changes_its_key(change: dict[str, object]) -> None:
    assert a_build(**change) != a_build()


@pytest.mark.parametrize(
    "change", [{"texts": ["y"]}, {"files": [b"other"]}, {"files": []}]
)
def test_each_input_of_a_record_changes_its_key(change: dict[str, object]) -> None:
    assert a_record(**change) != a_record()


def test_moving_text_between_fields_changes_the_key() -> None:
    joined = a_record(texts=["ab", "c"], files=[])

    assert joined != a_record(texts=["a", "bc"], files=[])


def test_the_output_and_preprocessor_arguments_are_not_part_of_an_objects_key() -> None:
    plain = ["-O2", "-c", "src/worker.cc"]
    noisy = ["-O2", "-DX=1", "-D", "Y", "-UZ", "-I/a", "-I", "/b", "-isystem", "/c"]
    noisy += ["-iquote", "/d", "-include", "pre.h", "-MMD", "-MF", "x.d", "-MT"]
    noisy += ["x.o", "-o", "x.o", "-c", "src/worker.cc"]

    assert an_object(args=noisy) == an_object(args=plain)


def test_key_args_drops_the_output_names_and_the_preprocessors_arguments() -> None:
    args = ["-DX", "-I", "/a", "-I/b", "-ox.o", "-O2", "-o", "y", "-MD", "f.c"]

    assert key_args(args) == ["-O2", "f.c"]


def test_key_args_keeps_the_order_of_what_it_keeps() -> None:
    assert key_args(["-b", "-a", "-c"]) == ["-b", "-a", "-c"]


def test_key_args_keeps_a_flag_that_only_starts_like_one_it_drops() -> None:
    args = ["-include-pch", "x.pch", "-fopenmp", "-Wl,-o,x"]

    assert key_args(args) == args


UNIT = ["clang", "-O2", "-I/inc", "-c", "-o", "worker.o", "src/worker.cc"]
IMAGE = "sha256:" + "1" * 64


def a_unit_record(**changes: object) -> str:
    fields: dict[str, object] = {
        "args": UNIT,
        "cwd": "/os",
        "root": "/os",
        "image": IMAGE,
        "env": {"CPATH": None, "SOURCE_DATE_EPOCH": "1"},
    }
    fields.update(changes)
    return unit_record_key(**fields)  # type: ignore[arg-type]


def test_the_unit_keys_are_64_lowercase_hex_digits() -> None:
    keys = (
        a_unit_record(),
        unit_record_child_key(a_unit_record(), "d" * 64),
        unit_object_key(a_unit_record(), ["mull text"]),
    )
    for key in keys:
        assert re.fullmatch("[0-9a-f]{64}", key)


def test_no_unit_key_equals_a_key_of_another_kind() -> None:
    record = a_unit_record()
    keys = [
        an_object(),
        a_program(),
        a_build(),
        a_record(),
        record,
        unit_record_child_key(record, "d" * 64),
        unit_object_key(record, []),
    ]

    assert len(set(keys)) == len(keys)


def test_a_child_key_and_an_object_key_of_the_same_words_differ() -> None:
    record = a_unit_record()

    assert unit_record_child_key(record, "x") != unit_object_key(record, ["x"])


@pytest.mark.parametrize(
    "change",
    [
        {"args": [*UNIT, "-DX=1"]},
        {"args": ["clang++", *UNIT[1:]]},
        {"args": [*UNIT[:2], "-I/other", *UNIT[3:]]},
        {"cwd": "/elsewhere"},
        {"root": "/elsewhere"},
        {"image": "sha256:" + "2" * 64},
        {"env": {"CPATH": None}},
    ],
)
def test_each_input_of_a_unit_record_changes_its_key(change: dict[str, object]) -> None:
    assert a_unit_record(**change) != a_unit_record()


def test_the_output_arguments_are_not_part_of_a_unit_records_key() -> None:
    other = ["clang", "-O2", "-I/inc", "-MMD", "-MF", "x.d", "-MT", "x.o"]
    other += ["-c", "-o", "elsewhere.o", "src/worker.cc"]

    assert a_unit_record(args=other) == a_unit_record()


def test_a_set_variable_changes_a_unit_records_key() -> None:
    absent = a_unit_record(env={"CPATH": None})

    assert a_unit_record(env={"CPATH": "/x"}) != absent
    assert a_unit_record(env={"CPATH": "/x"}) != a_unit_record(env={"CPATH": "/y"})


def test_an_absent_variable_differs_from_an_empty_one() -> None:
    assert a_unit_record(env={"CPATH": ""}) != a_unit_record(env={"CPATH": None})


def test_the_order_of_the_variables_does_not_change_a_unit_records_key() -> None:
    forward = a_unit_record(env={"A": "1", "B": None})

    assert a_unit_record(env={"B": None, "A": "1"}) == forward


def test_a_unit_object_key_follows_the_record_and_the_text() -> None:
    record = a_unit_record()
    key = unit_object_key(record, ["a", "b"])

    assert key != unit_object_key(record, ["a", "c"])
    assert key != unit_object_key(record, ["ab"])
    assert key != unit_object_key(unit_record_child_key(record, "d" * 64), ["a", "b"])


def test_a_child_key_follows_its_parent_and_the_digest() -> None:
    record = a_unit_record()
    child = unit_record_child_key(record, "d" * 64)

    assert child != record
    assert child != unit_record_child_key(record, "e" * 64)
    assert child != unit_record_child_key(child, "d" * 64)


def test_without_outputs_drops_what_names_an_output() -> None:
    args = ["-O2", "-o", "x.o", "-MF", "x.d", "-MD", "-Ia", "-ox", "-MTy", "f.c"]

    assert without_outputs(args) == ["-O2", "-Ia", "f.c"]


def test_a_python_key_follows_the_tree_text() -> None:
    assert python_key("Module(body=[])") != python_key("Module(body=[Pass()])")
    assert re.fullmatch("[0-9a-f]{64}", python_key("Module(body=[])"))
