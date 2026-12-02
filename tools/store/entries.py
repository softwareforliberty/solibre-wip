"""The store's file system: its layout and the locks that save work."""

from __future__ import annotations

import fcntl
import subprocess
from collections.abc import Sequence
from pathlib import Path

LOCKS = "locks"
COMMAND_NOT_FOUND = 127


class StoreError(Exception):
    """A misuse of the store."""


class CommandNotFoundError(StoreError):
    """The command the store was asked to run does not exist."""


def lock(store: Path, name: str, command: Sequence[str]) -> int:
    """Run a command while holding the store's lock of that name.

    A second process asking for the same lock waits until the first one's
    command ends, so only one of them does the work behind the lock.

    Args:
        store: The store's folder.
        name: The lock's name, one path component.
        command: The command and its arguments.

    Returns:
        The command's exit status.

    Raises:
        StoreError: If the name is not one path component.
        CommandNotFoundError: If the command cannot be started.
    """
    if not name or "/" in name or name in (".", ".."):
        raise StoreError(f"bad lock name '{name}'")
    folder = store / LOCKS
    folder.mkdir(parents=True, exist_ok=True)
    with (folder / name).open("a", encoding="utf-8") as handle:
        fcntl.flock(handle, fcntl.LOCK_EX)
        try:
            return subprocess.run(command, check=False).returncode  # noqa: S603
        except FileNotFoundError as err:
            raise CommandNotFoundError(f"cannot run {command[0]}") from err
