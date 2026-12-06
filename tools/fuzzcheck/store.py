"""The edge to the store: pass records and fuzz corpora, by its command line.

The store is reached only by `python -m tools.store`, with the folder the
audit gave, so the store alone writes it.
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

from tools.fuzzcheck.check import Harness, Merge
from tools.fuzzcheck.core import RUN_OPTIONS, pass_texts

_ERROR_PREFIX = "store: "
_COMMIT_FILE = "commit"


class StoreToolError(RuntimeError):
    """The store's command line could not be run, or answered with an error."""


class Store:
    """The store's pass records and fuzz corpora."""

    def __init__(self, store: Path, scratch: Path) -> None:
        """Remember the store's folder and a folder for this check's files.

        Args:
            store: The store's folder.
            scratch: A folder the runner owns, for the files it hands the store.
        """
        self._store = store
        self._scratch = scratch

    def pass_key(self, harness: Harness, week: str) -> str:
        """Return the key of the harness's fuzz pass record.

        Args:
            harness: The harness.
            week: The ISO week.

        Returns:
            The key, which covers the harness's build, options and week, and the
            names and bytes of its seed corpus.
        """
        build_key = harness.key_file.read_text(encoding="utf-8").strip()
        seeds = sorted(path for path in harness.seeds.iterdir() if path.is_file())
        texts = pass_texts(build_key, [path.name for path in seeds], week)
        command = ["records", "key"]
        for text in texts:
            command += ["--text", text]
        for seed in seeds:
            command += ["--file", str(seed)]
        return self._run(command).stdout.strip()

    def passed_commit(self, key: str) -> str | None:
        """Return the commit a pass was recorded at, if there is a record."""
        found = self._run(["records", "file", key, _COMMIT_FILE]).stdout.strip()
        if not found:
            return None
        return Path(found).read_text(encoding="utf-8").strip()

    def record_pass(self, key: str, commit: str) -> None:
        """Write a pass record, holding the commit, under the key."""
        commit_file = self._scratch / _COMMIT_FILE
        commit_file.write_text(commit + "\n", encoding="utf-8")
        self._run(["records", "pass", "--key", key, "--file", str(commit_file)])

    def corpus(self, name: str) -> Path | None:
        """Return the harness's fuzz corpus folder, if it has one."""
        found = self._run(["fuzz", "path", name]).stdout.strip()
        return Path(found) if found else None

    def merge(self, harness: Harness, inputs: Path) -> Merge:
        """Merge an explored run's inputs into the harness's fuzz corpus.

        Args:
            harness: The harness, whose program is the merge command.
            inputs: The folder of the inputs the run added.

        Returns:
            What the store added, or its message when it kept no corpus.
        """
        fuzzer = [
            str(harness.program),
            *RUN_OPTIONS,
            f"-artifact_prefix={self._scratch / 'merge-'}",
        ]
        done = self._run(
            ["fuzz", "merge", harness.name, "--inputs", str(inputs), "--", *fuzzer],
            check=False,
        )
        sys.stderr.write(done.stderr)
        if done.returncode != 0:
            return Merge(added=0, over=False, error=_message(done.stderr))
        words = done.stdout.split()
        try:
            return Merge(added=int(words[1]), over=words[5] == "1", error=None)
        except (IndexError, ValueError) as err:
            raise StoreToolError(f"unexpected answer: '{done.stdout.strip()}'") from err

    def _run(
        self, command: list[str], *, check: bool = True
    ) -> subprocess.CompletedProcess[str]:
        full = [sys.executable, "-m", "tools.store", "--store", str(self._store)]
        try:
            done = subprocess.run(  # noqa: S603 - the command is this module's own
                [*full, *command],
                check=False,
                text=True,
                capture_output=True,
            )
        except OSError as err:
            raise StoreToolError(f"could not run the store: {err}") from err
        if check and done.returncode != 0:
            raise StoreToolError(_message(done.stderr))
        return done


def _message(stderr: str) -> str:
    """Return the store's last error line, without its prefix."""
    lines = [line for line in stderr.splitlines() if line.startswith(_ERROR_PREFIX)]
    if not lines:
        return "the store failed"
    return lines[-1].removeprefix(_ERROR_PREFIX)
