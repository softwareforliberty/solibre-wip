"""What the recorder's tests share: how a run is shown, and its digest line."""

from __future__ import annotations

import re
from collections.abc import Callable
from dataclasses import dataclass

_DIGEST = re.compile(r"inputs [0-9a-f]{64}\n")


@dataclass(frozen=True)
class Recording:
    """What the recorder printed and returned."""

    status: int
    stdout: str
    stderr: str


Recorder = Callable[..., Recording]


def inputs_of(record: Recorder, *program: str) -> str:
    """Record a program that must have known inputs, and return the line."""
    done = record(*program)
    assert done.status == 0, done.stdout + done.stderr
    assert _DIGEST.fullmatch(done.stdout), done.stdout
    return done.stdout


def is_digest_line(text: str) -> bool:
    """Tell whether a text is exactly one `inputs <sha256>` line."""
    return _DIGEST.fullmatch(text) is not None
