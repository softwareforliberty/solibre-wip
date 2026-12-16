"""Command line: python -m tools.vendortree record|has-record|check SRC..."""

import hashlib
import os
import stat
import sys
from collections.abc import Iterator, Sequence
from pathlib import Path

from tools.vendortree.record import Entry, compare, format_record, parse_record

RECORD = ".get-release"
STAMP = ".get-version"
PASSES = "--passes"
_USAGE = "usage: vendortree record SRC | has-record SRC | check [--passes DIR] SRC..."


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


def _stat_key(src: Path) -> str | None:
    """Digest what a tree's entries say of themselves, or None when unreadable.

    The tree's path, and each entry's path, mode, size, inode and change
    times: a write, a chmod, an added or removed entry or a new record
    changes the change time (ctime), which no one but the kernel sets, so a
    tree with the same key holds the same bytes as when it was hashed.
    """
    lines = [os.fsencode(src)]
    try:
        for path in _paths(src):
            info = path.lstat()
            lines.append(
                f"{info.st_mode:o} {info.st_size} {info.st_ino} "
                f"{info.st_mtime_ns} {info.st_ctime_ns} ".encode()
                + os.fsencode(path.relative_to(src))
            )
    except OSError:
        return None
    return hashlib.sha256(b"\n".join(sorted(lines))).hexdigest()


def _paths(src: Path) -> Iterator[Path]:
    """Yield a tree's folder, then every entry under it.

    Raises:
        OSError: A folder cannot be listed.
    """
    yield src
    for root, dirs, files in os.walk(src, onerror=_raise):
        for name in dirs + files:
            yield Path(root) / name


def _raise(err: OSError) -> None:
    raise err


def _load(src: Path) -> list[Entry] | None:
    """Read a tree's record, or None when it is missing or malformed."""
    try:
        return parse_record((src / RECORD).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None


def _check(names: Sequence[str], passes: Path | None) -> int:
    """Check each tree against its record, skipping one passed unchanged.

    With a passes folder, a tree whose stat key has a file there passed
    before and has not changed since, so it is not hashed again; a tree that
    passes leaves its key's file.
    """
    status = 0
    for name in sorted(names, key=os.fsencode):
        src = Path(name)
        key = _stat_key(src) if passes is not None else None
        if passes is not None and key is not None and (passes / key).exists():
            continue
        recorded = _load(src)
        actual = walk(src) if recorded is not None else []
        lines = compare(name, recorded, actual)
        if lines:
            print("\n".join(lines))
            status = 1
        elif passes is not None and key is not None:
            passes.mkdir(parents=True, exist_ok=True)
            (passes / key).touch()
    return status


def _passes_option(args: Sequence[str]) -> tuple[Path | None, list[str]]:
    """Split ``--passes DIR`` off the front of check's arguments.

    Returns:
        The passes folder, or None without the option, and the trees; no
        trees when the option has no folder, which makes a usage error.
    """
    if args[:1] != [PASSES]:
        return None, list(args)
    if len(args) < 2:
        return None, []
    return Path(args[1]), list(args[2:])


def main(argv: Sequence[str]) -> int:
    """Write a record, test for one, or check trees against theirs.

    ``check --passes DIR`` keeps a file in DIR for each tree that passed,
    named by its stat key, and hashes such a tree again only once it changed.

    Returns:
        0 on success, 1 when a tree differs or has no readable record (or,
        for ``has-record``, has none), and 2 for a usage error.
    """
    command, trees = (argv[0], argv[1:]) if argv else ("", [])
    if command == "check":
        passes, trees = _passes_option(trees)
        if trees:
            return _check(trees, passes)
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
