"""The store's keys: a SHA-256 of everything that makes an entry differ.

This module is pure: it hashes what it is given and reads nothing, so every
key is a function of its arguments alone. Each key's text starts with a
format line, so a change of the layout never reads an entry of an old one.
"""

from __future__ import annotations

import hashlib
from collections.abc import Iterable, Mapping, Sequence

_FORMAT = "solibre-store 1"

# Arguments that name an output or belong to the preprocessor, whose value
# is the next argument. The preprocessed text already says what they did.
_SPLIT_FLAGS = frozenset(
    {"-I", "-D", "-U", "-isystem", "-iquote", "-include", "-o", "-MF", "-MT", "-MQ"}
)
# The same, with the value written right after the flag, and flags with none.
_GLUED_FLAGS = ("-I", "-D", "-U", "-o", "-MF", "-MT", "-MQ")
_BARE_FLAGS = frozenset({"-MD", "-MMD", "-MP", "-MG"})

# Arguments that name an output or ask for a header list, whose value is the
# next argument; the store gives each of them again, in its own places.
_OUTPUT_FLAGS = frozenset({"-o", "-MF", "-MT", "-MQ"})
_OUTPUT_PREFIXES = ("-o", "-MF", "-MT", "-MQ")


def without_outputs(args: Sequence[str]) -> list[str]:
    """Drop the arguments that name an output or a header list.

    Args:
        args: A compiler's arguments.

    Returns:
        The other arguments, in order.
    """
    kept: list[str] = []
    skip_next = False
    for arg in args:
        if skip_next:
            skip_next = False
        elif arg in _OUTPUT_FLAGS:
            skip_next = True
        elif arg in _BARE_FLAGS or arg.startswith(_OUTPUT_PREFIXES):
            continue
        else:
            kept.append(arg)
    return kept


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


def unit_record_key(
    *,
    args: Sequence[str],
    cwd: str,
    root: str,
    image: str,
    env: Mapping[str, str | None],
) -> str:
    """Return the key at the root of a unit's chain of unit records.

    Args:
        args: The compile command, compiler first, whose output arguments
            are left out.
        cwd: The working folder of the compile.
        root: The checkout's root.
        image: The id of the image the compile runs in.
        env: The preprocessor's environment variables by name, each with
            its value or ``None`` when it is not set.

    Returns:
        The 64-digit key.
    """
    variables = [
        f"{name}\0" if value is None else f"{name}={value}"
        for name, value in sorted(env.items())
    ]
    return _digest(
        "unit-record",
        _text(*without_outputs(args)),
        _text(cwd, root, image),
        _text(*variables),
    )


def unit_record_child_key(key: str, digest: str) -> str:
    """Return the key of the record that follows a record whose digest differs.

    Args:
        key: The key of the record whose digest no longer matches.
        digest: The digest of what the unit's inputs hold now.

    Returns:
        The 64-digit key.
    """
    return _digest("unit-record-child", _text(key, digest))


def inputs_key(root: str, digest: str) -> str:
    """Return the key of a command's inputs, for a cache of its results.

    Args:
        root: The key at the root of the command's chain of unit records.
        digest: The digest of what the command read, as a record holds it.

    Returns:
        The 64-digit key, the same exactly when the inputs are.
    """
    return _digest("inputs", _text(root, digest))


def unit_object_key(record_key: str, texts: Sequence[str]) -> str:
    """Return the key of the record that names the object of a unit record.

    Args:
        record_key: The key of the unit record that matched.
        texts: The text the object's key covers beside the preprocessed
            source, such as the program's key text.

    Returns:
        The 64-digit key.
    """
    return _digest("unit-object", _text(record_key), _text(*texts))


def python_key(tree: str) -> str:
    """Key a Python source by what it does (mutation-speed R2).

    Args:
        tree: The source's syntax tree as ``tools.store.code_tree`` gives
            it: without comments, layout or docstrings.
    """
    return _digest("python", _text(tree))
