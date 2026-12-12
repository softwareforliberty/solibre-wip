"""Plan and take: which programs a store can hand over, and handing one over."""

from __future__ import annotations

from pathlib import Path

from tools.store import entries
from tools.store.programs import PROGRAM_FILE, PROGRAMS, mark_used


def take(store: Path, program_key: str, exe: Path) -> bool:
    """Put a program of the store in place, as a link was made to it.

    The program and its objects are marked used, as a link marks them.

    Args:
        store: The store's folder.
        program_key: The key of the program entry.
        exe: The path that becomes a link to the entry's program, whose
            folders are made if they are missing.

    Returns:
        ``True`` when the program is in place, ``False`` when the store has
        no such entry, in which case nothing is changed.
    """
    entry = entries.find(store, PROGRAMS, program_key)
    if entry is None:
        return False
    entries.replace_link(exe, entry / PROGRAM_FILE)
    mark_used(store, program_key)
    return True
