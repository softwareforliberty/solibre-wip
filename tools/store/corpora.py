"""The store's fuzz corpora: one folder of inputs per harness, merged into.

A corpus is a folder of versions behind a link: ``fuzz-corpus/<harness>`` is
a relative link to ``fuzz-corpus/.versions/<harness>.<id>/``. A merge builds
the next version in a stage, publishes it and moves the link by one rename,
so a reader sees one whole corpus (ADR 0010). Corpora are not entries: the
cap, the trim and the store's size leave ``fuzz-corpus/`` out.
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import time
import uuid
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.store import entries
from tools.store.errors import CorpusError, StoreError

CORPUS_FOLDER = "fuzz-corpus"
VERSIONS = ".versions"
CAP_BYTES = 16 * 1024 * 1024
GRACE_SECONDS = 3600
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


def _inputs(folder: Path) -> dict[str, int]:
    """Return the names of a folder's files and their sizes."""
    return {
        path.name: path.stat().st_size for path in folder.iterdir() if path.is_file()
    }


def _run(command: Sequence[str]) -> None:
    """Run a command with its output sent to this process's stderr.

    Raises:
        OSError: If the command cannot be started.
        CorpusError: If the command ends in a failure status or a signal.
    """
    done = subprocess.run(  # noqa: S603
        command,
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        stdin=subprocess.DEVNULL,
    )
    sys.stderr.write(done.stdout.decode("utf-8", "replace"))
    sys.stderr.flush()
    if done.returncode < 0:
        raise CorpusError(f"the command was killed by signal {-done.returncode}")
    if done.returncode:
        raise CorpusError(f"the command exited with status {done.returncode}")


def superseded_marker(version: Path) -> Path:
    """Return the file whose time says when a version stopped being current.

    It sits beside the version, as a file in it would be read as an input.
    """
    return version.with_name(f"{version.name}.superseded")


def _publish(store: Path, harness: str, stage: Path) -> None:
    """Publish a finished stage as a new version and move the link to it."""
    target = store / CORPUS_FOLDER / VERSIONS / f"{harness}.{uuid.uuid4().hex[:12]}"
    old = current(store, harness)
    if not entries.publish_at(target, stage):
        raise CorpusError(f"version {target.name} already exists")
    try:
        entries.replace_link(_link(store, harness), Path(VERSIONS) / target.name)
    except OSError:
        entries.discard(store, target)
        raise
    if old is not None:
        superseded_marker(old).touch()


def _discard_old_versions(store: Path, harness: str) -> None:
    """Discard the harness's versions nobody can still be reading.

    A version that is not current goes an hour after the merge that
    superseded it, or, never linked by a killed merge, an hour after it was
    made.
    """
    folder = store / CORPUS_FOLDER / VERSIONS
    if not folder.is_dir():
        return
    keep = current(store, harness)
    now = time.time()
    for version in folder.iterdir():
        if not version.is_dir() or version.name.rpartition(".")[0] != harness:
            continue
        if version.resolve() == keep:
            continue
        marker = superseded_marker(version)
        try:
            since = (marker if marker.exists() else version).stat().st_mtime
            if now - since > GRACE_SECONDS:
                entries.discard(store, version)
                marker.unlink(missing_ok=True)
        except OSError:
            continue  # Another merge's clean-up got there first.


def merge(store: Path, harness: str, inputs: Path, command: Sequence[str]) -> Merged:
    """Merge a folder of inputs into a harness's corpus as a new version.

    The command, given ``-merge=1 <stage> <inputs>``, copies into the stage
    (a copy of the current version) the inputs that add coverage. A merge
    that fails publishes nothing and leaves the link where it was.

    Args:
        store: The store's folder.
        harness: The harness's name.
        inputs: The folder of the run's new inputs.
        command: The harness's command and its fixed options.

    Returns:
        The inputs added, the inputs in the corpus and whether it is over
        the cap.

    Raises:
        StoreError: If the name is not a harness name.
        CorpusError: If the corpus could not be kept, with the reason.
    """
    _check_harness(harness)
    try:
        with entries.locked(store, f"fuzz-{harness}"):
            return _merge_locked(store, harness, inputs, command)
    except CorpusError as err:
        raise CorpusError(f"could not merge {harness}'s corpus: {err}") from err
    except OSError as err:
        reason = err.strerror or str(err)
        if isinstance(err, FileNotFoundError) and err.filename == command[0]:
            reason = f"cannot run {command[0]}"
        raise CorpusError(f"could not merge {harness}'s corpus: {reason}") from err


def _settle(store: Path, harness: str, final: Path, before: dict[str, int]) -> Merged:
    """Publish the finished stage unless it holds what the corpus did."""
    after = _inputs(final)
    if after.keys() != before.keys():
        _publish(store, harness, final)
    return Merged(
        added=len(after.keys() - before.keys()),
        total=len(after),
        over=sum(after.values()) > CAP_BYTES,
    )


def _merge_locked(
    store: Path, harness: str, inputs: Path, command: Sequence[str]
) -> Merged:
    _discard_old_versions(store, harness)
    old = current(store, harness)
    before = _inputs(old) if old else {}
    if not inputs.is_dir() or not any(inputs.iterdir()):
        return Merged(added=0, total=len(before), over=sum(before.values()) > CAP_BYTES)
    with entries.staged(store, f"fuzz-{harness}") as stage:
        if old:
            shutil.copytree(old, stage, dirs_exist_ok=True)
            # copytree gave the stage its source's age, and trim removes a
            # stage that is a day old.
            os.utime(stage)
        _run([*command, "-merge=1", str(stage), str(inputs)])
        if sum(_inputs(stage).values()) <= CAP_BYTES:
            return _settle(store, harness, stage, before)
        # A merge into an empty folder keeps the inputs that add coverage.
        with entries.staged(store, f"fuzz-{harness}-min") as second:
            _run([*command, "-merge=1", str(second), str(stage)])
            return _settle(store, harness, second, before)
