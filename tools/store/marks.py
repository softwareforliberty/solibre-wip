"""Marking use in one pass over the key files and stamps of a work folder."""

from __future__ import annotations

import os
import re
from collections.abc import Iterable, Iterator
from pathlib import Path

from tools.store import entries
from tools.store.builds import BUILDS
from tools.store.programs import PROGRAMS
from tools.store.units import OBJECTS, is_lazy

_KEY = re.compile(r"[0-9a-f]{64}\n?")
_KEY_FILE_SIZE = 65
_USED_KINDS = (OBJECTS, PROGRAMS, BUILDS)


def _files(root: Path, skip: frozenset[str]) -> Iterator[Path]:
    """Yield the regular files under a root or the root itself if it is one."""
    if root.is_file():
        yield root
        return
    for folder, names, files in os.walk(root):
        names[:] = [name for name in names if name not in skip]
        for name in files:
            yield Path(folder, name)


def _key_of(path: Path) -> str | None:
    """Return the key a small file holds alone, or ``None`` for any other file."""
    try:
        if path.is_symlink() or path.stat().st_size > _KEY_FILE_SIZE:
            return None
        text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError):
        return None
    return text.strip() if _KEY.fullmatch(text) else None


def mark_used(store: Path, roots: Iterable[Path], skip: frozenset[str]) -> int:
    """Mark as used each entry that a key file or stamp under the roots names.

    A run uses the entries its goals depend on even when it builds nothing,
    so one pass over the work folder marks them all (R35). A file that is
    not a lone key, and a key no entry has, mark nothing.

    Args:
        store: The store's folder.
        roots: Folders to read, or key files and stamps.
        skip: Names of folders not to enter.

    Returns:
        The number of entries marked.
    """
    keys = {
        key
        for root in roots
        for path in _files(root, skip)
        if (key := _key_of(path)) is not None
    }
    marked = [
        key
        for key in sorted(keys)
        if any(entries.find(store, kind, key) for kind in _USED_KINDS)
    ]
    for key in marked:
        entries.use(store, key)
    return len(marked)


def _is_stale_candidate(path: Path) -> bool:
    """Tell whether make reads a file's key as an entry's.

    Key files and stamps are; another lone key, such as a library's digest,
    is not, nor a key file a lazy compile or link wrote, whose entry is
    missing by design (lint-test-caches R27).
    """
    if path.suffix == ".key":
        return not is_lazy(path)
    return path.parent.name == "stamps"


def forget_gone(store: Path, roots: Iterable[Path], skip: frozenset[str]) -> int | None:
    """Remove each key file or stamp under the roots whose entry is gone.

    A trim can remove an entry that a work folder's key file still names;
    make, seeing the key file current, would never build it again, and a
    link reading it would fail. Removing the file makes make build the
    entry again. A store with no objects folder, as a step without the
    store mounted sees, removes nothing, since every entry would look gone.

    Args:
        store: The store's folder.
        roots: Folders to read, or key files and stamps.
        skip: Names of folders not to enter.

    Returns:
        The number of files removed, or ``None`` when the store has no
        objects folder and nothing was read.
    """
    if not (store / OBJECTS).is_dir():
        return None
    removed = 0
    for root in roots:
        for path in _files(root, skip):
            if not _is_stale_candidate(path):
                continue
            key = _key_of(path)
            if key is None or any(
                entries.find(store, kind, key) for kind in _USED_KINDS
            ):
                continue
            try:
                path.unlink()
            except OSError:
                continue
            removed += 1
    return removed
