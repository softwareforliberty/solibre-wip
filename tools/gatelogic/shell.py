"""Run the gate's Bash functions in a throwaway folder, for their tests.

The gate's checks are Bash. A test sources the gate's files, as the gate
does, and runs one of their functions in a folder of its own, with an
environment of its own: the gate's variables of the run the tests run in,
such as GATE_MODE or VIBES_RULES_BITE, never reach it.
"""

from __future__ import annotations

import os
import shlex
import subprocess
from collections.abc import Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path
from typing import Final

ROOT: Final = Path(__file__).resolve().parents[2]

# The variables a script gets besides those a test gives: git needs a home
# and a name to commit with.
_BASE_ENV: Final = {
    "GIT_AUTHOR_NAME": "gate tests",
    "GIT_AUTHOR_EMAIL": "gate-tests@invalid",
    "GIT_COMMITTER_NAME": "gate tests",
    "GIT_COMMITTER_EMAIL": "gate-tests@invalid",
    "GIT_CONFIG_NOSYSTEM": "1",
    "LC_ALL": "C",
}


@dataclass(frozen=True, slots=True)
class Outcome:
    """How a script ended: its exit status, and everything it printed."""

    status: int
    output: str


def run_bash(
    script: str,
    *,
    cwd: Path,
    sources: Sequence[str] = (),
    env: Mapping[str, str] | None = None,
) -> Outcome:
    """Run a Bash script in a folder, after sourcing the gate's files.

    Args:
        script: The Bash to run once the files are sourced.
        cwd: The folder it runs in, which is also its home.
        sources: The files to source first, as paths from the checkout's
            root.
        env: The variables to set besides PATH and git's.

    Returns:
        The script's exit status and its output, standard error included.
    """
    prelude = [f"source {shlex.quote(str(ROOT / name))}" for name in sources]
    done = subprocess.run(  # noqa: S603 - the shell is fixed, the script a test's
        ["bash", "-c", "\n".join([*prelude, script])],  # noqa: S607
        cwd=cwd,
        env={
            "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
            "HOME": str(cwd),
            **_BASE_ENV,
            **(env or {}),
        },
        check=False,
        text=True,
        capture_output=True,
    )
    return Outcome(done.returncode, done.stdout + done.stderr)
