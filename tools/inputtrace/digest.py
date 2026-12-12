"""The files behind a program's inputs, and the digest of what they hold.

This is the recorder's edge to the file system. Each input becomes one line
of a tab-separated access, path and value, and the digest is the SHA-256 of
the lines, sorted by path and then access.
"""

from __future__ import annotations

import hashlib
import os
import stat
from collections.abc import Callable, Iterable
from pathlib import Path

from tools.inputtrace.inputs import Access, Input

_CHUNK = 1 << 20


class CannotReadError(Exception):
    """An input whose content, listing or kind can't be read."""

    def __init__(self, path: str) -> None:
        """Name the path that couldn't be read."""
        super().__init__(f"cannot read {path}")


def _canonical(path: str) -> str:
    """Resolve the links in the folders of a path, but not one at its end."""
    parent, name = os.path.split(path)
    if name in ("", ".", ".."):
        return os.path.realpath(path)
    return os.path.join(os.path.realpath(parent), name)


def _under(root: str, path: str) -> bool:
    return path == root or path.startswith(root.rstrip("/") + "/")


def inside(root: Path, path: str) -> bool:
    """Say whether a path, or the file a link in it names, is under the root.

    Args:
        root: The folder the inputs must lie in.
        path: An absolute path, as a program named it.

    Returns:
        True when the path, with its dots taken out, its folders' links
        resolved, or all its links resolved, lies under the root.
    """
    base = os.path.realpath(root)
    candidates = (os.path.normpath(path), _canonical(path), os.path.realpath(path))
    return any(_under(base, candidate) for candidate in candidates)


def _sha_of_file(path: str) -> str:
    sha = hashlib.sha256()
    with open(path, "rb") as stream:
        while chunk := stream.read(_CHUNK):
            sha.update(chunk)
    return sha.hexdigest()


def _kind(mode: int) -> str:
    if stat.S_ISREG(mode):
        return "file"
    if stat.S_ISDIR(mode):
        return "dir"
    if stat.S_ISLNK(mode):
        return "link"
    return "other"


def _presence(path: str, *, follow: bool) -> str:
    try:
        status = os.stat(path) if follow else os.lstat(path)
    except FileNotFoundError:
        return "missing"
    except NotADirectoryError:
        return "missing"
    return _kind(status.st_mode)


def _content(path: str) -> str:
    if os.path.isdir(path):
        return "dir"
    if os.path.isfile(path):
        return _sha_of_file(path)
    return _kind(os.stat(path).st_mode)


def _listing(path: str) -> str:
    names = sorted(os.listdir(path))
    return hashlib.sha256(
        "\0".join(names).encode("utf-8", "surrogateescape")
    ).hexdigest()


def value(access: Access, path: str) -> str:
    """Read what an input's digest line holds of its path.

    Args:
        access: How the program used the path.
        path: The input's canonical path.

    Returns:
        The content's SHA-256, the listing's, or the kind or absence.

    Raises:
        CannotReadError: If the content, listing or kind can't be read.
    """
    try:
        if access is Access.CONTENT:
            return _content(path)
        if access is Access.LISTING:
            return _listing(path)
        return _presence(path, follow=access is Access.PRESENCE)
    except OSError as err:
        raise CannotReadError(path) from err


def lines(
    found: Iterable[Input],
    read: Callable[[Access, str], str] = value,
) -> list[str]:
    """Make the digest's lines of the inputs, sorted by path and access.

    Args:
        found: The inputs.
        read: How a value is read, which a caller with a cache replaces.

    Returns:
        One line for each, without its newline.

    Raises:
        CannotReadError: If an input's content, listing or kind can't be read.
    """
    canonical = [Input(i.access, _canonical(i.path)) for i in found]
    ordered = sorted(set(canonical), key=lambda i: (i.path, i.access.value))
    return [f"{i.access.value}\t{i.path}\t{read(i.access, i.path)}" for i in ordered]


def digest(found: Iterable[Input]) -> str:
    """Digest the inputs.

    Args:
        found: The inputs.

    Returns:
        The SHA-256, in hexadecimal, of the inputs' lines.

    Raises:
        CannotReadError: If an input's content, listing or kind can't be read.
    """
    text = "".join(f"{line}\n" for line in lines(found))
    return hashlib.sha256(text.encode("utf-8", "surrogateescape")).hexdigest()
