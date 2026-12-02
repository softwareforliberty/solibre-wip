"""The store's keys: a SHA-256 of everything that makes an entry differ.

This module is pure: it hashes what it is given and reads nothing, so every
key is a function of its arguments alone. Each key's text starts with a
format line, so a change of the layout never reads an entry of an old one.
"""

from __future__ import annotations

import hashlib
from collections.abc import Iterable, Sequence

_FORMAT = "solibre-store 1"

# Arguments that name an output or belong to the preprocessor, whose value
# is the next argument. The preprocessed text already says what they did.
_SPLIT_FLAGS = frozenset(
    {"-I", "-D", "-U", "-isystem", "-iquote", "-include", "-o", "-MF", "-MT", "-MQ"}
)
# The same, with the value written right after the flag, and flags with none.
_GLUED_FLAGS = ("-I", "-D", "-U", "-o", "-MF", "-MT", "-MQ")
_BARE_FLAGS = frozenset({"-MD", "-MMD", "-MP", "-MG"})


def key_args(args: Iterable[str]) -> list[str]:
    """Drop the output names and the preprocessor's arguments.

    The preprocessed source says what ``-I``, ``-D`` and their kin did, and
    the output names do not change what is made, so none of them belongs in
    a key.

    Args:
        args: A compiler's or linker's arguments.

    Returns:
        The other arguments, in order.
    """
    kept: list[str] = []
    skip_next = False
    for arg in args:
        if skip_next:
            skip_next = False
        elif arg in _SPLIT_FLAGS:
            skip_next = True
        elif arg in _BARE_FLAGS or arg.startswith(_GLUED_FLAGS):
            continue
        else:
            kept.append(arg)
    return kept


def _text(*values: str) -> list[bytes]:
    return [value.encode() for value in values]


def _digest(kind: str, *groups: Sequence[bytes]) -> str:
    """Hash groups of fields so that no two readings of them can agree."""
    digest = hashlib.sha256(f"{_FORMAT} {kind}\n".encode())
    for group in groups:
        digest.update(len(group).to_bytes(8, "big"))
        for field in group:
            digest.update(len(field).to_bytes(8, "big"))
            digest.update(field)
    return digest.hexdigest()


def object_key(
    *,
    preprocessed: bytes,
    args: Iterable[str],
    configs: Sequence[bytes],
    cwd: str,
    compiler: str,
) -> str:
    """Return the key of one compiled object.

    Args:
        preprocessed: The source after preprocessing.
        args: The compiler's arguments.
        configs: The contents of each ``--config`` file the arguments name.
        cwd: The working folder of the compile.
        compiler: The compiler identity.

    Returns:
        The 64-digit key.
    """
    return _digest(
        "object",
        [preprocessed],
        _text(*key_args(args)),
        configs,
        _text(cwd, compiler),
    )


def program_key(
    *,
    objects: Sequence[str],
    args: Iterable[str],
    libraries: Sequence[str],
    compiler: str,
    linker: str,
) -> str:
    """Return the key of one linked program, library or archive.

    Args:
        objects: The keys of its objects, in link order.
        args: The linker's arguments.
        libraries: The key or content digest of each library it names.
        compiler: The compiler identity.
        linker: The Tool identity of the linker it names, or an empty string.

    Returns:
        The 64-digit key.
    """
    return _digest(
        "program",
        _text(*objects),
        _text(*key_args(args)),
        _text(*libraries),
        _text(compiler, linker),
    )


def build_key(
    *,
    command: str,
    inputs: Sequence[bytes],
    texts: Sequence[str],
    tools: Sequence[str],
    afters: Sequence[str],
) -> str:
    """Return the key of one native or target build.

    Args:
        command: The text of the build command.
        inputs: The contents of each input file.
        texts: Further text the build depends on.
        tools: The Tool identity of each tool the build runs.
        afters: The keys of the builds it builds on.

    Returns:
        The 64-digit key.
    """
    return _digest(
        "build",
        _text(command),
        inputs,
        _text(*texts),
        _text(*tools),
        _text(*afters),
    )


def record_key(*, texts: Sequence[str], files: Sequence[bytes]) -> str:
    """Return the key of one test record.

    Args:
        texts: The text the record depends on.
        files: The contents of each file the record depends on.

    Returns:
        The 64-digit key.
    """
    return _digest("record", _text(*texts), files)
