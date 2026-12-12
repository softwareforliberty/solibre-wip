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
from typing import TextIO

from tools.store.errors import CommandNotFoundError, StoreError

LOCKS = "locks"
STAGE = "stage"
USED = "used"
TRASH = "trash"
TOP_FOLDERS = ("vendor", "tidy-cache")
COMMAND_NOT_FOUND = 127
SIGTERM_STATUS = 143


def _check_lock_name(name: str) -> None:
    if not name or "/" in name or name in (".", ".."):
        raise StoreError(f"bad lock name '{name}'")


@contextmanager
def _lock_file(store: Path, name: str) -> Iterator[TextIO]:
    """Open the store's lock file of that name, making its folder."""
    _check_lock_name(name)
    folder = store / LOCKS
    folder.mkdir(parents=True, exist_ok=True)
    with (folder / name).open("a", encoding="utf-8") as handle:
        yield handle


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
    with _lock_file(store, name) as handle:
        fcntl.flock(handle, fcntl.LOCK_EX)
        yield


@contextmanager
def try_locked(store: Path, name: str) -> Iterator[bool]:
    """Hold the store's lock of that name if it is free, without waiting.

    Args:
        store: The store's folder.
        name: The lock's name, one path component.

    Yields:
        ``True`` with the lock held, or ``False`` when another process has
        it.

    Raises:
        StoreError: If the name is not one path component.
    """
    with _lock_file(store, name) as handle:
        try:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            yield False
            return
        yield True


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
        kind: The entry's kind: ``objects``, ``programs``, ``builds``,
            ``records`` or ``units``.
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
    return publish_at(entry_path(store, kind, key), source)


def publish_at(target: Path, source: Path) -> bool:
    """Put a folder at a path by one rename, unless something is there.

    Args:
        target: Where the folder is to be, whose parent is made.
        source: The finished folder, on the same file system.

    Returns:
        ``True`` when the folder is now at ``target``, ``False`` when
        ``target`` already had a folder, which stays as it was.
    """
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


@contextmanager
def staged_at(stage: Path) -> Iterator[Path]:
    """Guard a stage folder at a path, removing it if its block does not end.

    The folder is removed when the block raises or the process is sent
    SIGTERM, so a killed run leaves no half-made stage. A block that ends
    leaves the folder to its caller: to rename into place, or to remove.

    Args:
        stage: The stage's path, which the block makes.

    Yields:
        The same path.
    """
    previous = signal.signal(signal.SIGTERM, _terminate)
    try:
        yield stage
    except BaseException:
        shutil.rmtree(stage, ignore_errors=True)
        raise
    finally:
        signal.signal(signal.SIGTERM, previous)


def discard(store: Path, path: Path) -> bool:
    """Remove a folder of the store, the one way anything leaves it.

    The folder is renamed into a trash folder of this call's own, which is
    then deleted, so two discards at once never delete the same tree and a
    reader sees the folder whole or gone.

    Args:
        store: The store's folder.
        path: The folder to remove, on the store's file system.

    Returns:
        ``True`` when this call removed the folder, ``False`` when it was
        already gone.
    """
    trash = store / TRASH
    trash.mkdir(parents=True, exist_ok=True)
    own = Path(tempfile.mkdtemp(prefix="trash-", dir=trash))
    try:
        try:
            path.rename(own / path.name)
        except FileNotFoundError:
            return False
        return True
    finally:
        shutil.rmtree(own, ignore_errors=True)


def make_top_folders(store: Path) -> None:
    """Make the store's top folders that are missing.

    A Subpath mount of ``vendor/`` or ``tidy-cache/`` fails to start a
    container when the folder is missing, so every command makes them.

    Args:
        store: The store's folder.
    """
    for name in TOP_FOLDERS:
        (store / name).mkdir(parents=True, exist_ok=True)


def replace_link(path: Path, target: Path) -> None:
    """Make ``path`` a link to ``target``, replacing what is there by rename.

    A reader finds the old link or the new one, never none. A folder of an
    older layout at ``path`` is removed first, as a rename cannot replace it.

    Args:
        path: The link to make, whose folder is made if it is missing.
        target: What it points at.
    """
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_dir() and not path.is_symlink():
        shutil.rmtree(path)
    partial = path.with_name(f".{path.name}.{os.getpid()}")
    partial.unlink(missing_ok=True)
    partial.symlink_to(target)
    partial.replace(path)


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
