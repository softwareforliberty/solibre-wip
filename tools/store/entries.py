"""The store's file system: its layout, stages, entries and locks."""

from __future__ import annotations

import errno
import fcntl
import os
import shutil
import signal
import subprocess
import tempfile
from collections.abc import Iterator, Sequence
from contextlib import contextmanager
from pathlib import Path
from types import FrameType

from tools.store.errors import CommandNotFoundError, StoreError

LOCKS = "locks"
STAGE = "stage"
USED = "used"
COMMAND_NOT_FOUND = 127
SIGTERM_STATUS = 143


def _check_lock_name(name: str) -> None:
    if not name or "/" in name or name in (".", ".."):
        raise StoreError(f"bad lock name '{name}'")


@contextmanager
def locked(store: Path, name: str) -> Iterator[None]:
    """Hold the store's lock of that name, waiting for whoever has it.

    Locks only save work: whoever waits looks again at what the holder was
    making before making it too.

    Args:
        store: The store's folder.
        name: The lock's name, one path component.

    Raises:
        StoreError: If the name is not one path component.
    """
    _check_lock_name(name)
    folder = store / LOCKS
    folder.mkdir(parents=True, exist_ok=True)
    with (folder / name).open("a", encoding="utf-8") as handle:
        fcntl.flock(handle, fcntl.LOCK_EX)
        yield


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
    with locked(store, name):
        try:
            return subprocess.run(command, check=False).returncode  # noqa: S603
        except FileNotFoundError as err:
            raise CommandNotFoundError(f"cannot run {command[0]}") from err


def entry_path(store: Path, kind: str, key: str) -> Path:
    """Return where the entry of a key is, or would be.

    Args:
        store: The store's folder.
        kind: The entry's kind: ``objects``, ``programs``, ``builds`` or
            ``records``.
        key: The entry's key.

    Returns:
        ``<store>/<kind>/<first two digits>/<key>``.
    """
    return store / kind / key[:2] / key


def find(store: Path, kind: str, key: str) -> Path | None:
    """Return the entry of a key, or ``None`` when the store lacks it."""
    path = entry_path(store, kind, key)
    return path if path.is_dir() else None


def publish(store: Path, kind: str, key: str, source: Path) -> bool:
    """Put a folder in place as the entry of a key, by one rename.

    A reader finds the whole entry or none. When another run published the
    key first, that entry stays as it was and this folder is left for the
    caller to remove.

    Args:
        store: The store's folder.
        kind: The entry's kind.
        key: The entry's key.
        source: The finished folder, on the store's file system.

    Returns:
        ``True`` when the folder became the entry, ``False`` when the key
        already had one.
    """
    target = entry_path(store, kind, key)
    target.parent.mkdir(parents=True, exist_ok=True)
    try:
        source.rename(target)
    except OSError as err:
        if err.errno in (errno.ENOTEMPTY, errno.EEXIST):
            return False
        raise
    return True


def _terminate(_signum: int, _frame: FrameType | None) -> None:
    raise SystemExit(SIGTERM_STATUS)


@contextmanager
def staged(store: Path, name: str) -> Iterator[Path]:
    """Make a stage folder of one's own, and remove it on every exit path.

    The folder is removed when the block ends, raises, or the process is
    sent SIGTERM, so a killed run leaves nothing in the store.

    Args:
        store: The store's folder.
        name: What the stage is for, which starts its folder's name.

    Yields:
        The new, empty stage folder.
    """
    folder = store / STAGE
    folder.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix=f"{name}-", dir=folder))
    # mkdtemp makes it private; a program in an entry runs as other users.
    stage.chmod(0o755)
    previous = signal.signal(signal.SIGTERM, _terminate)
    try:
        yield stage
    finally:
        signal.signal(signal.SIGTERM, previous)
        shutil.rmtree(stage, ignore_errors=True)


def use(store: Path, key: str) -> None:
    """Mark an entry as used now, in a stamp apart from the entry.

    Args:
        store: The store's folder.
        key: The key of the entry used.
    """
    folder = store / USED
    folder.mkdir(parents=True, exist_ok=True)
    stamp = folder / key
    stamp.touch()
    os.utime(stamp)


def write_file(path: Path, text: str) -> None:
    """Write a small file of a work volume whole, by one rename.

    Args:
        path: The file to write, which gets a new modification time.
        text: Its content.
    """
    path.parent.mkdir(parents=True, exist_ok=True)
    partial = path.with_name(f".{path.name}.{os.getpid()}")
    partial.write_text(text, encoding="utf-8")
    partial.replace(path)
