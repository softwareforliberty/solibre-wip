"""The edge to libFuzzer: running a harness, over folders, and saving finds.

A harness is a libFuzzer program, so its command line is spelled here and only
here, with the store's merge.
"""

from __future__ import annotations

import shutil
import subprocess
from collections.abc import Sequence
from pathlib import Path

from tools.fuzzcheck.check import Harness, Run
from tools.fuzzcheck.core import RUN_OPTIONS

_FIND_PREFIXES = ("crash-", "timeout-", "leak-", "oom-")


class Fuzzer:
    """Runs harnesses and keeps their finds and logs."""

    def __init__(self, finds_root: Path, scratch: Path) -> None:
        """Remember where finds and scratch files go.

        Args:
            finds_root: The folder that holds a folder of finds for each harness.
            scratch: A folder the runner owns, for logs and new inputs.
        """
        self._finds_root = finds_root
        self._scratch = scratch

    def empty_finds(self, name: str) -> Path:
        """Empty and return the harness's folder for finds."""
        folder = self._finds_root / name
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
        return folder

    def count_inputs(self, folders: Sequence[Path]) -> int:
        """Return the number of inputs in the folders together."""
        return sum(
            1 for folder in folders for path in folder.iterdir() if path.is_file()
        )

    def explore(
        self, harness: Harness, seconds: int, folders: Sequence[Path], finds: Path
    ) -> Run:
        """Search for new inputs for some seconds, over the folders.

        The run's new inputs go to an empty folder of its own, which comes first
        so libFuzzer writes there, and to no folder of the corpora.

        Args:
            harness: The harness to run.
            seconds: How long to search.
            folders: The seed corpus and the fuzz corpus's version, if any.
            finds: The folder libFuzzer saves a failing input to.

        Returns:
            What the run left, with the folder of the inputs it added.
        """
        inputs = self._scratch / f"{harness.name}-inputs"
        shutil.rmtree(inputs, ignore_errors=True)
        inputs.mkdir()
        options = [f"-max_total_time={seconds}"]
        return self._run(harness, options, [inputs, *folders], finds, inputs)

    def replay(self, harness: Harness, folders: Sequence[Path], finds: Path) -> Run:
        """Run each input of the folders once, searching for none.

        Args:
            harness: The harness to run.
            folders: The seed corpus and the fuzz corpus's version, if any.
            finds: The folder libFuzzer saves a failing input to.

        Returns:
            What the run left.
        """
        return self._run(harness, ["-runs=0"], folders, finds, None)

    def _run(
        self,
        harness: Harness,
        options: list[str],
        folders: Sequence[Path],
        finds: Path,
        inputs: Path | None,
    ) -> Run:
        log = self._scratch / f"{harness.name}.log"
        command = [
            str(harness.program),
            *RUN_OPTIONS,
            *options,
            f"-artifact_prefix={finds}/",
            *map(str, folders),
        ]
        with log.open("wb") as output:
            done = subprocess.run(  # noqa: S603 - the program is the Makefile's own
                command, check=False, stdout=output, stderr=subprocess.STDOUT
            )
        return Run(status=done.returncode, find=_find(finds), log=log, inputs=inputs)


def _find(finds: Path) -> str | None:
    saved = sorted(
        path.name for path in finds.iterdir() if path.name.startswith(_FIND_PREFIXES)
    )
    return saved[0] if saved else None
