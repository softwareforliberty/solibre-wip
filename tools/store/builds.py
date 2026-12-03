"""Native and target builds: made once in a stage, by their key."""

from __future__ import annotations

import os
import subprocess
import sys
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.store import entries
from tools.store.errors import CommandNotFoundError, StoreError
from tools.store.identity import tool_identity
from tools.store.key import build_key

BUILDS = "builds"
FRAGMENT_SUFFIX = ".entry.d"
_BUILD_FOLDER = "build"
_INSTALL_FOLDER = "install"


@dataclass(frozen=True)
class Build:
    """One build: what it is called, where it lands, and what its key covers."""

    name: str
    prefix: Path
    stamp: Path
    inputs: Sequence[Path]
    texts: Sequence[str]
    tools: Sequence[str]
    afters: Sequence[Path]
    command: Sequence[str]


def _read(path: Path) -> bytes:
    try:
        return path.read_bytes()
    except OSError as err:
        raise StoreError(f"cannot read {path}") from err


def key_of(build: Build) -> str:
    """Return the key of a build.

    The key covers the command's text, each input's content, each text, each
    tool's identity and the key of each build it builds on, and never where
    the entry will be.

    Args:
        build: The build.

    Returns:
        The 64-digit key.

    Raises:
        StoreError: If an input or a key file cannot be read.
        CommandNotFoundError: If a tool cannot be found.
    """
    return build_key(
        command="\n".join(build.command),
        inputs=[_read(path) for path in build.inputs],
        texts=build.texts,
        tools=[tool_identity(tool) for tool in build.tools],
        afters=[_read(path).decode("utf-8").strip() for path in build.afters],
    )


def _make_in_stage(store: Path, key: str, build: Build) -> int:
    """Run the command in a stage of its own and publish what it installs."""
    with entries.staged(store, f"build-{build.name}") as stage:
        folder = stage / _BUILD_FOLDER
        install = stage / _INSTALL_FOLDER
        folder.mkdir()
        install.mkdir()
        prefix = build.prefix.absolute()
        env = {
            **os.environ,
            "STORE_PREFIX": str(prefix),
            "DESTDIR": str(install),
            "STORE_BUILD": str(folder),
        }
        try:
            # The descriptors stay open: make's jobserver is in two of them,
            # which a sub-make of the command reads (R44).
            done = subprocess.run(  # noqa: S603 - the command is the caller's
                build.command, check=False, env=env, close_fds=False
            )
        except FileNotFoundError as err:
            raise CommandNotFoundError(f"cannot run {build.command[0]}") from err
        if done.returncode != 0:
            return done.returncode
        made = install / str(prefix).lstrip("/")
        if not made.is_dir():
            print(f"store: {build.name} installed nothing in {prefix}", file=sys.stderr)
            return 1
        entries.publish(store, BUILDS, key, made)
        return 0


def build_entry(store: Path, build: Build) -> int:
    """Build an entry unless the store has its key, and link to it.

    On a miss the command runs once, under the key's lock, in an empty build
    folder of a stage with ``STORE_PREFIX`` (the prefix link's path),
    ``DESTDIR`` (the stage's install root) and ``STORE_BUILD`` (the build
    folder); what it installs under the prefix becomes the entry. Either way
    the prefix becomes a link to the entry, and the stamp holds its key.

    Args:
        store: The store's folder.
        build: The build.

    Returns:
        0 on success, else the status of the command that failed.

    Raises:
        StoreError: If the build is incomplete or a file it reads is missing.
        CommandNotFoundError: If the command or a tool cannot be found.
    """
    if not build.command:
        raise StoreError(
            "usage: build --name <name> --prefix <link> --stamp <file> -- <command>"
        )
    key = key_of(build)
    if entries.find(store, BUILDS, key) is None:
        with entries.locked(store, f"build-{key}"):
            if entries.find(store, BUILDS, key) is None:
                status = _make_in_stage(store, key, build)
                if status != 0:
                    return status
    entries.use(store, key)
    entry = entries.entry_path(store, BUILDS, key)
    entries.replace_link(build.prefix, entry)
    entries.write_file(build.stamp, f"{key}\n")
    fragment = build.stamp.with_name(build.stamp.name + FRAGMENT_SUFFIX)
    entries.write_file(fragment, f"{build.stamp}: {entry}\n")
    return 0
