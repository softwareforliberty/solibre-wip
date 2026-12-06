"""The store's fuzz corpora: one folder of inputs per harness, merged into.

A corpus is a folder of versions behind a link: ``fuzz-corpus/<harness>`` is
a relative link to ``fuzz-corpus/.versions/<harness>.<id>/``. A merge builds
the next version in a stage, publishes it and moves the link by one rename,
so a reader sees one whole corpus (ADR 0010). Corpora are not entries: the
cap, the trim and the store's size leave ``fuzz-corpus/`` out.
"""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
import uuid
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.store import entries
from tools.store.errors import StoreError

CORPUS_FOLDER = "fuzz-corpus"
VERSIONS = ".versions"
_HARNESS = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_-]*")


@dataclass(frozen=True)
class Merged:
    """What a merge did: inputs added, inputs in the corpus, over the cap."""

    added: int
    total: int
    over: bool


def _check_harness(harness: str) -> None:
    if not _HARNESS.fullmatch(harness):
        raise StoreError(f"bad harness name '{harness}'")


def _link(store: Path, harness: str) -> Path:
    return store / CORPUS_FOLDER / harness


def current(store: Path, harness: str) -> Path | None:
    """Return the folder of a harness's current version, or ``None``.

    Args:
        store: The store's folder.
        harness: The harness's name.

    Returns:
        The version's resolved folder, or ``None`` when the harness has no
        corpus yet.

    Raises:
        StoreError: If the name is not a harness name.
    """
    _check_harness(harness)
    link = _link(store, harness)
    return link.resolve() if link.is_dir() else None


def _count(folder: Path) -> int:
    return sum(1 for path in folder.iterdir() if path.is_file())


def _run(command: Sequence[str]) -> None:
    """Run a command with its output sent to this process's stderr."""
    done = subprocess.run(  # noqa: S603
        command,
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        stdin=subprocess.DEVNULL,
    )
    sys.stderr.write(done.stdout.decode("utf-8", "replace"))
    sys.stderr.flush()


def _publish(store: Path, harness: str, stage: Path) -> None:
    """Publish a finished stage as a new version and move the link to it."""
    target = store / CORPUS_FOLDER / VERSIONS / f"{harness}.{uuid.uuid4().hex[:12]}"
    if not entries.publish_at(target, stage):
        raise StoreError(f"version {target.name} already exists")
    entries.replace_link(_link(store, harness), Path(VERSIONS) / target.name)


def merge(store: Path, harness: str, inputs: Path, command: Sequence[str]) -> Merged:
    """Merge a folder of inputs into a harness's corpus as a new version.

    The command, given ``-merge=1 <stage> <inputs>``, copies into the stage
    (a copy of the current version) the inputs that add coverage.

    Args:
        store: The store's folder.
        harness: The harness's name.
        inputs: The folder of the run's new inputs.
        command: The fuzzer's command and its fixed options.

    Returns:
        The inputs added, the inputs in the corpus and whether it is over
        the cap.

    Raises:
        StoreError: If the name is not a harness name.
    """
    _check_harness(harness)
    with entries.locked(store, f"fuzz-{harness}"):
        old = current(store, harness)
        before = _count(old) if old else 0
        if not inputs.is_dir() or not any(inputs.iterdir()):
            return Merged(added=0, total=before, over=False)
        with entries.staged(store, f"fuzz-{harness}") as stage:
            if old:
                shutil.copytree(old, stage, dirs_exist_ok=True)
            _run([*command, "-merge=1", str(stage), str(inputs)])
            total = _count(stage)
            if total == before:
                return Merged(added=0, total=total, over=False)
            _publish(store, harness, stage)
        return Merged(added=total - before, total=total, over=False)
