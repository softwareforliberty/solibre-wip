"""The release record's format and the pristine comparison (R2, R3, R7)."""

from __future__ import annotations

from dataclasses import dataclass

KINDS = ("f", "d", "l")
REMEDY_DIRTY = "{src}: not pristine; run 'make distclean' then 'make vendor'"
REMEDY_MISSING = "{src}: no release record; run 'make vendor'"


@dataclass(frozen=True)
class Entry:
    """One file, folder or symlink of a tree.

    Attributes:
        kind: ``f`` for a file, ``d`` for a folder, ``l`` for a symlink.
        mode: The permission bits.
        digest: The SHA-256 of a file's content or a link's target, ``-``
            for a folder.
        path: The path under the tree, with ``/`` separators.
    """

    kind: str
    mode: int
    digest: str
    path: str


def _path_bytes(path: str) -> bytes:
    return path.encode()


def format_record(entries: list[Entry]) -> str:
    """Render the entries as record lines, sorted by path bytes."""
    ordered = sorted(entries, key=lambda entry: _path_bytes(entry.path))
    return "".join(f"{e.kind} {e.mode:o} {e.digest} {e.path}\n" for e in ordered)


def _parse_line(line: str) -> Entry:
    parts = line.split(" ", 3)
    if len(parts) != 4 or parts[0] not in KINDS:
        raise ValueError(f"malformed record line: {line!r}")
    try:
        mode = int(parts[1], 8)
    except ValueError:
        raise ValueError(f"malformed record line: {line!r}") from None
    return Entry(parts[0], mode, parts[2], parts[3])


def parse_record(text: str) -> list[Entry]:
    """Parse the lines of a record.

    Raises:
        ValueError: A line is malformed.
    """
    lines = text.split("\n")
    if lines[-1] == "":
        lines.pop()
    return [_parse_line(line) for line in lines]


def compare(src: str, recorded: list[Entry] | None, actual: list[Entry]) -> list[str]:
    """Return the pristine check's lines for one tree, empty when pristine.

    A tree with no record gives only the missing-record line. Otherwise each
    difference gets a line in path byte order, then the remedy.
    """
    if recorded is None:
        return [REMEDY_MISSING.format(src=src)]
    want = {entry.path: entry for entry in recorded}
    have = {entry.path: entry for entry in actual}
    lines = []
    for path in sorted(want.keys() | have.keys(), key=_path_bytes):
        if path not in have:
            lines.append(f"{src}/{path}: removed")
        elif path not in want:
            lines.append(f"{src}/{path}: added")
        elif want[path] != have[path]:
            lines.append(f"{src}/{path}: changed")
    if lines:
        lines.append(REMEDY_DIRTY.format(src=src))
    return lines
