"""The store's vendor folders: the sources of each pin, filled once."""

from __future__ import annotations

import os
import subprocess
from collections.abc import Sequence
from pathlib import Path

from tools.store import entries
from tools.store.errors import CommandNotFoundError, StoreError

VENDOR = "vendor"
SOURCES = "src"


def _check_folder_name(name: str) -> None:
    if not name or "/" in name or name in (".", ".."):
        raise StoreError(f"bad vendor folder name '{name}'")


def _lock_name(folder: str) -> str:
    return f"vendor-{folder}"


def missing(store: Path, folders: Sequence[str]) -> list[str]:
    """Return the folders the store's ``vendor/`` lacks, in the order given.

    Args:
        store: The store's folder.
        folders: Vendor folder names, such as ``org.musl@1.2.5-0123456789ab``.

    Returns:
        The names with no folder in ``vendor/``.

    Raises:
        StoreError: If a name is not one path component.
    """
    for name in folders:
        _check_folder_name(name)
    return [name for name in folders if not (store / VENDOR / name).is_dir()]


def fill(store: Path, folder: str, command: Sequence[str]) -> int:
    """Fill a vendor folder once, in a stage, and put it in place by a rename.

    Under the folder's lock: with the folder present nothing runs, which is
    the case of a second fill that waited. Otherwise the command runs with
    ``VENDOR_SRC`` an empty folder of a stage, and only when it succeeds
    does that folder become ``vendor/<folder>``, whole.

    Args:
        store: The store's folder.
        folder: The vendor folder's name.
        command: The command that writes the sources into ``VENDOR_SRC``.

    Returns:
        The command's status, or 0 when the folder was already there.

    Raises:
        StoreError: If the name is not one path component.
        CommandNotFoundError: If the command cannot be started.
    """
    _check_folder_name(folder)
    with entries.locked(store, _lock_name(folder)):
        target = store / VENDOR / folder
        if target.is_dir():
            return 0
        with entries.staged(store, f"vendor-{folder}") as stage:
            sources = stage / SOURCES
            sources.mkdir()
            env = {**os.environ, "VENDOR_SRC": str(sources)}
            try:
                status = subprocess.run(  # noqa: S603
                    command, check=False, env=env
                ).returncode
            except FileNotFoundError as err:
                raise CommandNotFoundError(f"cannot run {command[0]}") from err
            if status == 0:
                target.parent.mkdir(parents=True, exist_ok=True)
                sources.rename(target)
            return status


def prune(store: Path, keep: Sequence[str], *, dry_run: bool) -> list[str]:
    """Remove each vendor folder that is not kept, under its fill's lock.

    Args:
        store: The store's folder.
        keep: The names of the folders to keep.
        dry_run: Whether to only name the folders, removing none.

    Returns:
        The names of the folders removed, or with ``dry_run`` those that
        would be, sorted.
    """
    folder = store / VENDOR
    names = sorted(
        path.name
        for path in folder.iterdir()
        if path.is_dir() and path.name not in keep
    )
    removed = []
    for name in names:
        if dry_run:
            removed.append(name)
            continue
        with entries.locked(store, _lock_name(name)):
            if entries.discard(store, folder / name):
                removed.append(name)
    return removed
