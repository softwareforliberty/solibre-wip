"""The store's seed trees and amd64 root file systems.

Both are things only this tool writes, each published once by a stage and a
rename and never changed after. Neither is an entry: trimming and the
store's size do not count them. Their stages lie inside their own folders,
named ``.stage-<name>``, which the listings skip.
"""

from __future__ import annotations

import shutil
import subprocess
from collections.abc import Sequence
from pathlib import Path
from typing import BinaryIO

from tools.store import entries
from tools.store.errors import StoreError

SEED = "seed"
AMD64 = "amd64"
WORK = Path("/os")
_STAGE_PREFIX = ".stage-"
_UNPACK_ROOTFS = (
    "tar",
    "-x",
    "--numeric-owner",
    "--same-owner",
    "--same-permissions",
    "--xattrs",
    "--xattrs-include=*",
)


def _check_name(name: str) -> None:
    if not name or "/" in name or name in (".", "..") or name.startswith("-"):
        raise StoreError(f"bad name '{name}'")


def _published(folder: Path) -> list[str]:
    """Return the names of the folders in a folder, but not its stages."""
    if not folder.is_dir():
        return []
    return sorted(
        path.name
        for path in folder.iterdir()
        if path.is_dir() and not path.name.startswith(".")
    )


def _remove_stages(folder: Path) -> None:
    """Remove every stage in a folder, which a killed run may have left."""
    if folder.is_dir():
        for stage in folder.glob(f"{_STAGE_PREFIX}*"):
            shutil.rmtree(stage, ignore_errors=True)


def _empty(folder: Path) -> None:
    """Empty a folder in place, which may be a mount point."""
    folder.mkdir(parents=True, exist_ok=True)
    for child in folder.iterdir():
        if child.is_dir() and not child.is_symlink():
            shutil.rmtree(child)
        else:
            child.unlink()


def seed_list(store: Path) -> list[str]:
    """Return the commits whose seed tree the store has, sorted."""
    return _published(store / SEED)


def seed_prune(store: Path, keep: Sequence[str]) -> list[str]:
    """Remove each seed tree not kept, and return their commits, sorted."""
    removed: list[str] = []
    for commit in seed_list(store):
        if commit not in keep and entries.discard(store, store / SEED / commit):
            removed.append(commit)
    return removed


def seed_prepare(
    store: Path, commit: str, archive: BinaryIO, work: Path = WORK
) -> None:
    """Empty the work folder and unpack the commit's archive into it.

    Removes any stage a killed build left. It only unpacks: the build is
    the caller's, a sandboxed step, because it is the commit's own code.

    Args:
        store: The store's folder.
        commit: The commit's name.
        archive: The ``git archive`` tar, as a stream with a file number.
        work: The work folder, ``/os``.

    Raises:
        StoreError: If the name is bad or the archive does not unpack.
    """
    _check_name(commit)
    _remove_stages(store / SEED)
    _empty(work)
    status = subprocess.run(  # noqa: S603
        ["tar", "-x", "-C", str(work), "-f", "-"],  # noqa: S607
        stdin=archive,
        check=False,
    ).returncode
    if status != 0:
        _empty(work)
        raise StoreError("could not unpack the commit's files")


def seed_publish(store: Path, commit: str, work: Path = WORK) -> None:
    """Copy the built tree into a stage and publish it by a rename, once.

    Empties the work folder after, whatever happens. Removes no other seed
    tree: the caller prunes.

    Args:
        store: The store's folder.
        commit: The commit's name.
        work: The work folder, ``/os``, whose ``build/obj`` is the tree.

    Raises:
        StoreError: If the name is bad or the copy fails.
    """
    _check_name(commit)
    target = store / SEED / commit
    try:
        if target.is_dir():
            return
        target.parent.mkdir(parents=True, exist_ok=True)
        with entries.staged_at(target.parent / f"{_STAGE_PREFIX}{commit}") as stage:
            shutil.rmtree(stage, ignore_errors=True)
            copied = subprocess.run(  # noqa: S603
                ["cp", "-a", str(work / "build" / "obj"), str(stage)],  # noqa: S607
                check=False,
            ).returncode
            if copied != 0:
                raise StoreError("could not copy the build tree")
            if not entries.publish_at(target, stage):
                shutil.rmtree(stage, ignore_errors=True)
    finally:
        _empty(work)


def seed_abandon(store: Path, work: Path = WORK) -> None:
    """Empty the work folder and remove any seed stage."""
    _remove_stages(store / SEED)
    _empty(work)


def _rootfs_stage(store: Path, name: str) -> Path:
    return store / AMD64 / f"{_STAGE_PREFIX}{name}"


def rootfs_has(store: Path, name: str) -> bool:
    """Return whether ``amd64/<name>/`` is published."""
    _check_name(name)
    return (store / AMD64 / name).is_dir()


def rootfs_stage(store: Path, name: str, archive: BinaryIO) -> None:
    """Unpack a root file system tar into a stage, as root keeping all it holds.

    A stage a killed run left, of any name, is removed first. The stage is
    published only by ``rootfs_commit``, once the caller knows the whole
    stream arrived; a stream that fails to unpack, or holds nothing, leaves
    no stage.

    Args:
        store: The store's folder.
        name: The image's inputs hash.
        archive: The tar, as a stream with a file number.

    Raises:
        StoreError: If the name is bad or the tar does not unpack whole.
    """
    _check_name(name)
    _remove_stages(store / AMD64)
    stage = _rootfs_stage(store, name)
    with entries.staged_at(stage):
        stage.mkdir(parents=True)
        stage.chmod(0o755)
        status = subprocess.run(  # noqa: S603
            [*_UNPACK_ROOTFS, "-C", str(stage), "-f", "-"],
            stdin=archive,
            check=False,
        ).returncode
        if status != 0 or not any(stage.iterdir()):
            raise StoreError("could not unpack the root file system")


def rootfs_commit(store: Path, name: str) -> None:
    """Rename the stage of ``name`` to ``amd64/<name>/``.

    Raises:
        StoreError: If the name is bad or there is no stage of it.
    """
    _check_name(name)
    stage = _rootfs_stage(store, name)
    if not stage.is_dir():
        raise StoreError(f"no staged root file system {name}")
    if not entries.publish_at(store / AMD64 / name, stage):
        shutil.rmtree(stage, ignore_errors=True)


def rootfs_abandon(store: Path, name: str) -> None:
    """Remove the stage of ``name``, if there is one."""
    _check_name(name)
    shutil.rmtree(_rootfs_stage(store, name), ignore_errors=True)


def rootfs_drop(store: Path, name: str) -> bool:
    """Remove ``amd64/<name>/``, and return whether it was there."""
    _check_name(name)
    return entries.discard(store, store / AMD64 / name)
