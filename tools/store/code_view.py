"""The code of a C or C++ file, without the comments clang-tidy never reads.

A comment-only change to a widely included header once made c++ lint
lint every source that includes it again, 246 of them in 1,539 s
(W102), as the lint's key holds the raw bytes of every file a source
reads. The code view is what a second key holds instead: the file with
its comments taken out, but for those clang-tidy reads (NOLINT markers,
IWYU pragmas, argument comments such as ``/*size=*/`` and the comments
that close a namespace), and without its blank lines. After a line that
holds NOLINTNEXTLINE it holds the view of the line that follows, so a
comment put between the marker and its line changes the view. A file it
can't read to the end, such as one with a comment or string left open,
has no view. What a comment's text says to the compiler, as
-Wdocumentation reads it, is checked apart.
"""

from __future__ import annotations

import hashlib
import re
from pathlib import Path

# The suffixes of the files the view is made of; any other input is held by
# its bytes.
SUFFIXES = frozenset(
    {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inc", ".ipp"}
)

# The comments clang-tidy reads: they stay in the view as they are.
_KEPT = re.compile(rb"NOLINT|IWYU pragma|\A/\*\s*\w+\s*=\s*\*/\Z|\A//\s*namespace\b")
_NEXT_LINE = b"NOLINTNEXTLINE"
# A raw string's prefix, at the end of the code before its quote.
_RAW_PREFIX = re.compile(rb"(?:\A|[^A-Za-z0-9_])(?:u8|u|U|L)?R\Z")
_IDENTIFIER = frozenset(
    b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_"
)


class _UnreadableError(Exception):
    """A file the view can't follow to its end."""


class _Lines:
    """The view's physical lines as they are made.

    Each line also says whether it holds a NOLINTNEXTLINE.
    """

    def __init__(self) -> None:
        self.done: list[bytes] = []
        self.next_line: list[bool] = []
        self._line = bytearray()
        self._marked = False

    def add(self, text: bytes) -> None:
        self._line += text

    def code(self) -> bytes:
        return bytes(self._line)

    def keep_comment(self, comment: bytes) -> None:
        if _KEPT.search(comment):
            self._line += comment
            if _NEXT_LINE in comment:
                self._marked = True

    def end_line(self) -> None:
        self.done.append(bytes(self._line).rstrip())
        self.next_line.append(self._marked)
        self._line = bytearray()
        self._marked = False


def _string_end(data: bytes, at: int, quote: int) -> int:
    """Return the index after the closing quote of a string or character."""
    index = at + 1
    while index < len(data):
        byte = data[index]
        if byte == ord("\\"):
            index += 2
            continue
        if byte == quote:
            return index + 1
        if byte == ord("\n"):
            raise _UnreadableError
        index += 1
    raise _UnreadableError


def _raw_string_end(data: bytes, at: int) -> int:
    """Return the index after a raw string's closing quote; at is its quote."""
    opening = data.find(b"(", at + 1)
    if opening < 0:
        raise _UnreadableError
    closing = b")" + data[at + 1 : opening] + b'"'
    end = data.find(closing, opening + 1)
    if end < 0:
        raise _UnreadableError
    return end + len(closing)


def _number_end(data: bytes, at: int) -> int:
    """Return the index after a number, whose ' are digit separators."""
    index = at + 1
    while index < len(data):
        byte = data[index]
        exponent_sign = byte in b"+-" and data[index - 1] in b"eEpP"
        if not (byte in _IDENTIFIER or byte in b".'" or exponent_sign):
            break
        index += 1
    return index


def _add_text(lines: _Lines, text: bytes) -> None:
    """Add code that may span lines, ending a line at each newline."""
    parts = text.split(b"\n")
    for part in parts[:-1]:
        lines.add(part)
        lines.end_line()
    lines.add(parts[-1])


def _line_comment_end(data: bytes, at: int) -> int:
    """Return the index of the newline that ends a // comment.

    A backslash at the end of a line carries the comment on to the next.
    """
    index = at
    while True:
        newline = data.find(b"\n", index)
        if newline < 0:
            return len(data)
        if data[newline - 1 : newline] != b"\\":
            return newline
        index = newline + 1


def _comment(lines: _Lines, comment: bytes) -> None:
    """Keep a comment clang-tidy reads, and end the lines it spans."""
    lines.keep_comment(comment)
    for _ in range(comment.count(b"\n")):
        lines.end_line()


def _comment_end(data: bytes, index: int) -> int | None:
    """Return where the comment at index ends, or None when none starts there."""
    two = data[index : index + 2]
    if two == b"//":
        return _line_comment_end(data, index)
    if two == b"/*":
        close = data.find(b"*/", index + 2)
        if close < 0:
            raise _UnreadableError
        return close + 2
    return None


def _token_end(lines: _Lines, data: bytes, index: int) -> int:
    """Return where the code token at index ends: a string, a number or a byte."""
    byte = data[index]
    previous = data[index - 1] if index > 0 else 0
    if byte == ord('"'):
        if _RAW_PREFIX.search(lines.code()):
            return _raw_string_end(data, index)
        return _string_end(data, index, byte)
    if byte == ord("'"):
        return _string_end(data, index, byte)
    if byte in b"0123456789" and previous not in _IDENTIFIER:
        return _number_end(data, index)
    return index + 1


def _lines_of(data: bytes) -> _Lines:
    """Split a file into its physical lines, comments taken out."""
    lines = _Lines()
    index = 0
    while index < len(data):
        end = _comment_end(data, index)
        if end is not None:
            _comment(lines, data[index:end])
        elif data[index] == ord("\n"):
            lines.end_line()
            end = index + 1
        else:
            end = _token_end(lines, data, index)
            if data[index] == ord('"'):
                _add_text(lines, data[index:end])
            else:
                lines.add(data[index:end])
        index = end
    lines.end_line()
    return lines


def code_view(data: bytes) -> bytes | None:
    """Return the code view of a C or C++ file's bytes.

    Args:
        data: The file's content.

    Returns:
        The view, or ``None`` when the file can't be followed to its end.
    """
    try:
        lines = _lines_of(data)
    except _UnreadableError:
        return None
    kept: list[bytes] = []
    for number, line in enumerate(lines.done):
        view = line
        if lines.next_line[number]:
            following = lines.done[number + 1] if number + 1 < len(lines.done) else b""
            view += b"\0next:" + following
        if view:
            kept.append(view)
    return b"\n".join(kept)


def code_value(path: str) -> str | None:
    """Return what the code key holds of a file: its view's SHA-256.

    Args:
        path: The file's path.

    Returns:
        ``code:`` and the view's SHA-256, or ``None`` when the file is not
        C or C++ by its suffix, or has no view.

    Raises:
        OSError: If the file can't be read.
    """
    if Path(path).suffix not in SUFFIXES:
        return None
    view = code_view(Path(path).read_bytes())
    if view is None:
        return None
    return "code:" + hashlib.sha256(view).hexdigest()
