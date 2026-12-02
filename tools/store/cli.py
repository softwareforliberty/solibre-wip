"""The store's command line: python -m tools.store --store <dir> <command>."""

from __future__ import annotations

import sys
from collections.abc import Sequence
from pathlib import Path

from tools.store import entries

_USAGE = "usage: --store <dir> <command>"
_LOCK_USAGE = "usage: lock <name> -- <command>"


def _lock(store: Path, args: Sequence[str]) -> int:
    if len(args) < 3 or args[1] != "--":
        raise entries.StoreError(_LOCK_USAGE)
    try:
        return entries.lock(store, args[0], args[2:])
    except entries.CommandNotFoundError as err:
        print(f"store: {err}", file=sys.stderr)
        return entries.COMMAND_NOT_FOUND


def _run(store: Path, command: str, args: Sequence[str]) -> int:
    if command == "lock":
        return _lock(store, args)
    raise entries.StoreError(f"unknown command '{command}'")


def main(argv: Sequence[str]) -> int:
    """Run one command of the store.

    Returns:
        The command's status, which a failed command passes through, or 2
        for a usage error, after printing ``store: <message>``.
    """
    try:
        if len(argv) < 3 or argv[0] != "--store":
            raise entries.StoreError(_USAGE)
        return _run(Path(argv[1]), argv[2], argv[3:])
    except entries.StoreError as err:
        print(f"store: {err}", file=sys.stderr)
        return 2
