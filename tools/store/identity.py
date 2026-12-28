"""The identity of a tool: what it says about itself and its own bytes."""

from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from tools.store.errors import CommandNotFoundError

# The folder, in the temporary folder, where each tool's identity is kept for
# the other runs of the store in the same step: a build step runs the store
# thousands of times, and each run started the tool and hashed it again, once
# or twice a unit. A step's temporary folder is its own and goes with it, and
# the image, and so the tool, can't change while a step runs.
_KEPT = "solibre-tool-identity"


def tool_identity(command: str) -> str:
    """Return a tool's ``--version`` output and its executable's SHA-256.

    A new build of a tool, even at the same version, so gets another
    identity, and every key that covers it changes. The identity is kept in
    the step's temporary folder, under the executable's path, size, times
    and inode, for the store's other runs in the same step.

    Args:
        command: The tool's name or path.

    Returns:
        The two parts as one line of text.

    Raises:
        CommandNotFoundError: If the tool cannot be found or run.
    """
    path = shutil.which(command)
    if path is None:
        raise CommandNotFoundError(f"cannot run {command}")
    real = Path(path).resolve()
    kept = _kept_path(real)
    if kept is not None:
        try:
            return kept.read_text(encoding="utf-8")
        except OSError:
            pass
    try:
        said = subprocess.run(  # noqa: S603 - the tool is the caller's own
            [path, "--version"],
            capture_output=True,
            check=False,
            text=True,
        )
    except OSError as err:
        raise CommandNotFoundError(f"cannot run {command}") from err
    digest = hashlib.sha256(real.read_bytes()).hexdigest()
    identity = f"{said.stdout}{said.stderr}\n{digest}"
    if kept is not None:
        _keep(kept, identity)
    return identity


def file_digest(path: Path) -> str:
    """Return the SHA-256 of a file's bytes, kept for the step's other runs.

    A link digests every library it reads, libc++ and HarfBuzz among them, and
    a step links hundreds of programs. The digest is kept as a tool's identity
    is, under the file's path, size, times and inode, so a library built again
    in the step is digested again.

    Args:
        path: The file.

    Returns:
        Its digest, in hexadecimal.
    """
    real = path.resolve()
    kept = _kept_path(real, "file")
    if kept is not None:
        try:
            return kept.read_text(encoding="utf-8")
        except OSError:
            pass
    digest = hashlib.sha256(real.read_bytes()).hexdigest()
    if kept is not None:
        _keep(kept, digest)
    return digest


def _kept_path(real: Path, kind: str = "tool") -> Path | None:
    """Return where a file's identity is kept, or None when it can't be stat'd."""
    try:
        found = real.stat()
    except OSError:
        return None
    mark = (
        f"{kind}\0{real}\0{found.st_size}\0{found.st_mtime_ns}"
        f"\0{found.st_ctime_ns}\0{found.st_ino}"
    )
    name = hashlib.sha256(mark.encode("utf-8", "surrogateescape")).hexdigest()
    return Path(tempfile.gettempdir()) / _KEPT / name


def _keep(kept: Path, identity: str) -> None:
    """Write a tool's identity whole, by one rename; a failure only costs time."""
    try:
        kept.parent.mkdir(parents=True, exist_ok=True)
        partial = kept.with_name(f".{kept.name}.{os.getpid()}")
        partial.write_text(identity, encoding="utf-8")
        partial.replace(kept)
    except OSError:
        return
