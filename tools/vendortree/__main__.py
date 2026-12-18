"""Command line: python -m tools.vendortree record|has-record SRC."""

import hashlib
import os
import stat
import sys
from collections.abc import Sequence
from pathlib import Path

from tools.vendortree.record import Entry, format_record, parse_record

RECORD = ".get-release"
STAMP = ".get-version"
_USAGE = "usage: vendortree record SRC | has-record SRC"


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _describe(path: Path, rel: str) -> Entry:
    info = path.lstat()
    mode = stat.S_IMODE(info.st_mode)
    if stat.S_ISLNK(info.st_mode):
        return Entry("l", mode, _digest(os.fsencode(os.readlink(path))), rel)
    if stat.S_ISDIR(info.st_mode):
        return Entry("d", mode, "-", rel)
    return Entry("f", mode, _digest(path.read_bytes()), rel)


def walk(src: Path) -> list[Entry]:
    """Describe every entry of a tree but the stamp and the record."""
    entries = []
    for root, dirs, files in os.walk(src):
        for name in dirs + files:
            path = Path(root) / name
            rel = path.relative_to(src).as_posix()
            if rel not in (RECORD, STAMP):
                entries.append(_describe(path, rel))
    return entries


def _load(src: Path) -> list[Entry] | None:
    """Read a tree's record, or None when it is missing or malformed."""
    try:
        return parse_record((src / RECORD).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None


def main(argv: Sequence[str]) -> int:
    """Write a tree's release record, or test that it has one.

    Returns:
        0 on success, 1 when ``has-record`` finds no readable record, and 2
        for a usage error.
    """
    command, trees = (argv[0], argv[1:]) if argv else ("", [])
    if command in ("record", "has-record") and len(trees) == 1:
        src = Path(trees[0])
        if command == "has-record":
            return 0 if _load(src) is not None else 1
        (src / RECORD).write_text(format_record(walk(src)), encoding="utf-8")
        return 0
    print(_USAGE, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
