"""The code view: what a comment-only change keeps, and what it doesn't."""

# Covers: W102
from __future__ import annotations

from pathlib import Path

import pytest

from tools.store.code_view import code_value, code_view

HEADER = b"""// The widget's size.
#pragma once

namespace solibre {

/// The width of a widget, in points.
struct Size {
  int width = 0;  // never negative
};

}  // namespace solibre
"""


def view(text: bytes) -> bytes:
    found = code_view(text)
    assert found is not None
    return found


def test_a_comment_only_change_keeps_the_view() -> None:
    changed = HEADER.replace(
        b"/// The width of a widget, in points.",
        b"/// The width of a widget, in points.\n///\n/// It is never negative.",
    ).replace(b"// never negative", b"")
    assert view(changed) == view(HEADER)


def test_blank_lines_do_not_count() -> None:
    assert view(HEADER.replace(b"struct Size {", b"\n\nstruct Size {")) == view(HEADER)


def test_a_code_change_changes_the_view() -> None:
    assert view(HEADER.replace(b"int width = 0;", b"int width = 1;")) != view(HEADER)


@pytest.mark.parametrize(
    "comment",
    [
        b"// NOLINT(readability-magic-numbers)",
        b"// IWYU pragma: keep",
        b"/*width=*/",
        b"// namespace other",
    ],
)
def test_the_comments_clang_tidy_reads_stay(comment: bytes) -> None:
    with_it = HEADER.replace(b"// never negative", comment)
    assert view(with_it) != view(HEADER)


def test_a_comment_between_nolintnextline_and_its_line_counts() -> None:
    marked = b"// NOLINTNEXTLINE(misc-x)\nint f();\n"
    moved = b"// NOLINTNEXTLINE(misc-x)\n/// f.\nint f();\n"
    assert view(moved) != view(marked)
    assert view(b"/// f.\n" + marked) == view(marked)


def test_comment_markers_in_strings_are_code() -> None:
    text = b'const char *kUrl = "http://x/*y";\nint z;\n'
    assert view(text) == text.rstrip(b"\n")
    assert (
        view(b'const char *kRaw = R"(a // b)";\n') == b'const char *kRaw = R"(a // b)";'
    )


def test_digit_separators_are_not_characters() -> None:
    assert view(b"int big = 1'000'000; // a million\n") == b"int big = 1'000'000;"


def test_a_line_comment_ending_in_a_backslash_goes_on() -> None:
    assert view(b"// a \\\nint hidden;\nint shown;\n") == b"int shown;"


@pytest.mark.parametrize("text", [b"/* open", b'char *s = "open\n', b'R"x(open'])
def test_a_file_left_open_has_no_view(text: bytes) -> None:
    assert code_view(text) is None


def test_the_value_is_held_only_for_c_and_cxx_files(tmp_path: Path) -> None:
    header = tmp_path / "size.h"
    header.write_bytes(HEADER)
    data = tmp_path / "size.kdl"
    data.write_bytes(HEADER)
    value = code_value(str(header))
    assert value is not None
    assert value.startswith("code:")
    assert code_value(str(data)) is None
