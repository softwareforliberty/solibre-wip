"""The edge to libFuzzer: running a harness, over folders, and saving finds.

A harness is a libFuzzer program, so its command line is spelled here and only
here, with the store's merge.
"""

from __future__ import annotations

import os
import shutil
import subprocess
from collections.abc import Sequence
from pathlib import Path

from tools.fuzzcheck.check import Harness, Run
from tools.fuzzcheck.core import RUN_OPTIONS

_FIND_PREFIXES = ("crash-", "timeout-", "leak-", "oom-")
# The fork mode's own function, whose allocation LLVM 18 leaks.
_FORK_FRAME = "fuzzer::FuzzWithFork"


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
        self,
        harness: Harness,
        seconds: int,
        folders: Sequence[Path],
        finds: Path,
        processes: int = 1,
    ) -> Run:
        """Search for new inputs for some seconds, over the folders.

        The run's new inputs go to an empty folder of its own, which comes first
        so libFuzzer writes there, and to no folder of the corpora; in fork
        mode, too, libFuzzer adds each child's new inputs to the first folder.

        Args:
            harness: The harness to run.
            seconds: How long to search.
            folders: The seed corpus and the fuzz corpus's version, if any.
            finds: The folder libFuzzer saves a failing input to.
            processes: How many processes search, in libFuzzer's fork mode
                when over 1 (fuzz-memory R5).

        Returns:
            What the run left, with the folder of the inputs it added.
        """
        inputs = self._scratch / f"{harness.name}-inputs"
        shutil.rmtree(inputs, ignore_errors=True)
        inputs.mkdir()
        options = [f"-max_total_time={seconds}"]
        if processes > 1:
            options.append(f"-fork={processes}")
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
        env = None
        if any(option.startswith("-fork=") for option in options):
            env = self._fork_environment()
        with log.open("wb") as output:
            done = subprocess.run(  # noqa: S603 - the program is the Makefile's own
                command, check=False, stdout=output, stderr=subprocess.STDOUT, env=env
            )
        return Run(status=done.returncode, find=_find(finds), log=log, inputs=inputs)

    def _fork_environment(self) -> dict[str, str]:
        """Return the environment of a fork mode run.

        LLVM 18's fork mode leaks an allocation of its own when its parent
        ends, which LeakSanitizer reported as the run's failure with no find.
        The suppression names only frames under fuzzer::FuzzWithFork, which no
        child's stack holds, so a leak in a harness still fails its child.
        """
        suppressions = self._scratch / "fork-leak.supp"
        suppressions.write_text(f"leak:{_FORK_FRAME}\n", encoding="utf-8")
        env = dict(os.environ)
        given = env.get("LSAN_OPTIONS")
        option = f"suppressions={suppressions}"
        env["LSAN_OPTIONS"] = f"{given}:{option}" if given else option
        return env


def _find(finds: Path) -> str | None:
    return min(
        (path.name for path in finds.iterdir() if path.name.startswith(_FIND_PREFIXES)),
        default=None,
    )
