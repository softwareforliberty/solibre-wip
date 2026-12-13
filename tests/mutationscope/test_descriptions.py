"""Reading the Makefile's build descriptions.

Covers: mutation-scope-narrow R1, R3
"""

from __future__ import annotations

import pytest

from tools.mutationscope.descriptions import parse
from tools.mutationscope.errors import InputError

TEXT = """\
program core/test_path
own core/test_path cc -c a.c
own core/test_path link cc -o x a.o
needs core/test_path gen/paths.h
needs core/test_path _references
program core/test_time
own core/test_time cc -c b.c
needs core/test_time gen/paths.h
made gen/paths.h write paths
made gen/paths.h more
wrote gen/paths.h /tmp/o/paths.h aa
made _references decode
"""


def test_a_program_holds_its_own_and_needs_lines_then_each_needed_targets() -> None:
    parsed = parse(TEXT)

    assert list(parsed) == ["core/test_path", "core/test_time"]
    assert parsed["core/test_path"] == (
        "own core/test_path cc -c a.c",
        "own core/test_path link cc -o x a.o",
        "needs core/test_path gen/paths.h",
        "needs core/test_path _references",
        "made gen/paths.h write paths",
        "made gen/paths.h more",
        "wrote gen/paths.h /tmp/o/paths.h aa",
        "made _references decode",
    )


def test_a_target_several_programs_need_is_in_each() -> None:
    parsed = parse(TEXT)

    assert parsed["core/test_time"] == (
        "own core/test_time cc -c b.c",
        "needs core/test_time gen/paths.h",
        "made gen/paths.h write paths",
        "made gen/paths.h more",
        "wrote gen/paths.h /tmp/o/paths.h aa",
    )


def test_a_target_no_program_needs_is_in_none() -> None:
    parsed = parse(TEXT + "made gen/unused.h x\n")

    assert all("unused" not in line for lines in parsed.values() for line in lines)


def test_blank_lines_are_skipped_and_no_text_holds_no_program() -> None:
    assert parse("") == {}
    assert parse("\n\nprogram a\n\n") == {"a": ()}


@pytest.mark.parametrize(
    "line",
    [
        "program",
        "program a b",
        "own a",
        "needs a",
        "needs a b c",
        "made t",
        "wrote t path",
        "wrote t path digest extra",
        "unknown a b",
    ],
)
def test_a_malformed_line_raises_the_input_error_naming_it(line: str) -> None:
    with pytest.raises(InputError, match=line):
        parse("program a\n" + line + "\n")


def test_an_own_or_needs_line_before_its_program_raises() -> None:
    for line in ("own a text", "needs a t"):
        with pytest.raises(InputError, match="no program a"):
            parse(line + "\nprogram a\n")
    with pytest.raises(InputError, match="no program b"):
        parse("program a\nown b text\n")
