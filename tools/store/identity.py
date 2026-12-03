"""The identity of a tool: what it says about itself and its own bytes."""

from __future__ import annotations

import hashlib
import shutil
import subprocess
from pathlib import Path

from tools.store.errors import CommandNotFoundError


def tool_identity(command: str) -> str:
    """Return a tool's ``--version`` output and its executable's SHA-256.

    A new build of a tool, even at the same version, so gets another
    identity, and every key that covers it changes.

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
    try:
        said = subprocess.run(  # noqa: S603 - the tool is the caller's own
            [path, "--version"],
            capture_output=True,
            check=False,
            text=True,
        )
    except OSError as err:
        raise CommandNotFoundError(f"cannot run {command}") from err
    digest = hashlib.sha256(Path(path).resolve().read_bytes()).hexdigest()
    return f"{said.stdout}{said.stderr}\n{digest}"
