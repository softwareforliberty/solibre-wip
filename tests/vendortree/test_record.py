# Covers: console-shell R2, R3, R7
from __future__ import annotations

import pytest

from tools.vendortree.record import (
    REMEDY_DIRTY,
    REMEDY_MISSING,
    Entry,
    compare,
    format_record,
    parse_record,
)

FILE = Entry("f", 0o644, "aa", "a.c")
FOLDER = Entry("d", 0o755, "-", "b")
LINK = Entry("l", 0o777, "cc", "z")


def test_a_record_is_one_line_per_entry() -> None:
    assert format_record([FILE]) == "f 644 aa a.c\n"


def test_a_record_is_sorted_by_path_bytes() -> None:
    low = Entry("f", 0o644, "dd", "a.c")
    high = Entry("f", 0o644, "ee", "a/b")
    capital = Entry("f", 0o644, "ff", "Z")

    lines = format_record([high, low, capital]).splitlines()

    assert [line.split(" ")[3] for line in lines] == ["Z", "a.c", "a/b"]


def test_a_record_parses_back_to_its_entries() -> None:
    entries = [FILE, FOLDER, LINK]

    assert parse_record(format_record(entries)) == entries


def test_a_path_may_hold_spaces() -> None:
    entry = Entry("f", 0o600, "ab", "dir/a file")

    assert parse_record(format_record([entry])) == [entry]


def test_an_empty_record_has_no_entries() -> None:
    assert parse_record("") == []


@pytest.mark.parametrize(
    "line",
    ["f 644 aa", "x 644 aa a.c", "f zz aa a.c", ""],
    ids=["too few fields", "unknown kind", "mode not octal", "blank line"],
)
def test_a_bad_line_is_a_value_error(line: str) -> None:
    with pytest.raises(ValueError, match="malformed record line"):
        parse_record(f"{format_record([FILE])}{line}\n")


def test_a_pristine_tree_has_no_lines() -> None:
    assert compare("s", [FILE, FOLDER], [FOLDER, FILE]) == []


def test_a_missing_record_gives_only_its_remedy() -> None:
    assert compare("s", None, [FILE]) == [REMEDY_MISSING.format(src="s")]
    assert REMEDY_MISSING.format(src="s") == ("s: no release record; run 'make vendor'")


def test_each_kind_of_difference_is_named_with_the_remedy_last() -> None:
    changed = Entry("f", 0o755, "aa", "a.c")
    added = Entry("f", 0o644, "dd", "y")

    lines = compare("s", [FILE, FOLDER], [changed, added])

    assert lines == [
        "s/a.c: changed",
        "s/b: removed",
        "s/y: added",
        REMEDY_DIRTY.format(src="s"),
    ]
    assert REMEDY_DIRTY.format(src="s") == (
        "s: not pristine; run 'make distclean' then 'make vendor'"
    )


@pytest.mark.parametrize(
    "actual",
    [
        Entry("d", 0o644, "aa", "a.c"),
        Entry("f", 0o600, "aa", "a.c"),
        Entry("f", 0o644, "bb", "a.c"),
    ],
    ids=["type", "mode", "content"],
)
def test_a_changed_type_mode_or_content_is_changed(actual: Entry) -> None:
    assert compare("s", [FILE], [actual])[0] == "s/a.c: changed"


def test_differences_are_in_path_byte_order() -> None:
    old = [Entry("f", 0o644, "1", "a/b"), Entry("f", 0o644, "2", "a.c")]
    new = [Entry("f", 0o644, "3", "a/b"), Entry("f", 0o644, "4", "a.d")]

    lines = compare("s", old, new)

    assert lines[:3] == ["s/a.c: removed", "s/a.d: added", "s/a/b: changed"]
