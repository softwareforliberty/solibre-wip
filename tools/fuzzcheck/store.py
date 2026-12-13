"""The edge to the store: pass records and fuzz corpora, by its command line.

The store is reached only by `python -m tools.store`, with the folder the
audit gave, so the store alone writes it.
"""

from __future__ import annotations

import os
import subprocess
import sys
from collections.abc import Callable
from pathlib import Path

from tools.fuzzcheck.check import Harness, Merge
from tools.fuzzcheck.core import (
    RUN_OPTIONS,
    FuzzCheckError,
    HeaderListError,
    build_texts,
    pass_texts,
    source_paths,
    source_texts,
)

_ERROR_PREFIX = "store: "
_COMMIT_FILE = "commit"


Runner = Callable[[list[str]], "subprocess.CompletedProcess[str]"]


class StoreToolError(FuzzCheckError):
    """The store's command line could not be run, or answered with an error."""


def run_store_command(arguments: list[str]) -> subprocess.CompletedProcess[str]:
    """Run `python -m tools.store` with the arguments and capture its output."""
    return subprocess.run(  # noqa: S603 - the command is this module's own
        [sys.executable, "-m", "tools.store", *arguments],
        check=False,
        text=True,
        capture_output=True,
    )


class Store:
    """The store's pass records and fuzz corpora."""

    def __init__(
        self, store: Path, scratch: Path, run: Runner = run_store_command
    ) -> None:
        """Remember the store's folder and a folder for this check's files.

        Args:
            store: The store's folder.
            scratch: A folder the runner owns, for the files it hands the store.
            run: Runs the store's command line, which tests replace.
        """
        self._store = store
        self._scratch = scratch
        self._runner = run

    def pass_key(self, harness: Harness, week: str) -> str:
        """Return the key of the harness's fuzz pass record.

        Args:
            harness: The harness.
            week: The ISO week.

        Returns:
            The key, which covers the harness's sources and pin files, its
            options and week, and the names and bytes of its seed corpus; or
            its build in place of the sources when they can't be found.
        """
        basis, files = _basis(harness)
        seeds = sorted(path for path in harness.seeds.iterdir() if path.is_file())
        texts = pass_texts(basis, [path.name for path in seeds], week)
        command = ["records", "key"]
        for text in texts:
            command += ["--text", text]
        for file in [*files, *seeds]:
            command += ["--file", str(file)]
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
        command = [
            str(harness.program),
            *RUN_OPTIONS,
            f"-artifact_prefix={self._scratch / 'merge-'}",
        ]
        done = self._run(
            ["fuzz", "merge", harness.name, "--inputs", str(inputs), "--", *command],
            check=False,
        )
        sys.stderr.write(done.stderr)
        if done.returncode != 0:
            return Merge(added=0, over=False, error=_message(done.stderr))
        try:
            added, over = _answer(done.stdout)
        except (KeyError, ValueError) as err:
            raise StoreToolError(f"unexpected answer: '{done.stdout.strip()}'") from err
        return Merge(added=added, over=over, error=None)

    def _run(
        self, command: list[str], *, check: bool = True
    ) -> subprocess.CompletedProcess[str]:
        try:
            done = self._runner(["--store", str(self._store), *command])
        except OSError as err:
            raise StoreToolError(f"could not run the store: {err}") from err
        if check and done.returncode != 0:
            raise StoreToolError(_message(done.stderr))
        return done


def _basis(harness: Harness) -> tuple[list[str], list[Path]]:
    """Return the texts and files a harness's pass key stands on (R1, R4)."""
    root = Path.cwd()
    try:
        texts = [path.read_text(encoding="utf-8") for path in harness.header_lists]
        paths = source_paths(texts, str(root))
        files = [root / path for path in paths] + [root / pin for pin in harness.pins]
        if all(os.access(file, os.R_OK) and file.is_file() for file in files):
            pins = [str(pin) for pin in harness.pins]
            return source_texts(paths, pins), files
    except (OSError, UnicodeDecodeError, HeaderListError):
        pass
    build_key = harness.key_file.read_text(encoding="utf-8").strip()
    return build_texts(build_key), []


def _answer(stdout: str) -> tuple[int, bool]:
    """Read `added <n> inputs <total> over <0 or 1>`, as `fuzz merge` prints."""
    words = stdout.split()
    fields = dict(zip(words[::2], words[1::2], strict=False))
    return int(fields["added"]), fields["over"] == "1"


def _message(stderr: str) -> str:
    """Return the store's last error line, without its prefix."""
    lines = [line for line in stderr.splitlines() if line.startswith(_ERROR_PREFIX)]
    if not lines:
        return "the store failed"
    return lines[-1].removeprefix(_ERROR_PREFIX)
