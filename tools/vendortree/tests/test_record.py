# Covers: console-shell R2, R3
from __future__ import annotations

import pytest

from tools.vendortree.record import Entry, format_record, parse_record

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
