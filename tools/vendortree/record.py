"""The release record's format (R2, R3)."""

from __future__ import annotations

from dataclasses import dataclass

KINDS = ("f", "d", "l")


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
