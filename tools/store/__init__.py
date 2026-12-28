"""The store: keys, entries and records of what the builds make once."""

from collections.abc import Sequence

from tools.store.key import build_key, key_args, object_key, program_key, record_key


def main(argv: Sequence[str]) -> int:
    """Run one command of the store (tools.store.cli.main).

    The command line is imported only here, so a module of the store imported
    alone, and each command, loads only what it uses: the build runs the store
    thousands of times a gate, and loading every module took 50 ms of each.

    Returns:
        The command's status.
    """
    from tools.store.cli import main as run

    return run(argv)


__all__ = ["build_key", "key_args", "main", "object_key", "program_key", "record_key"]
