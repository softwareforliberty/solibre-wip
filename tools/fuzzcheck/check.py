"""The runner's flow, from choosing harnesses to their results.

It reaches the world only through the edges it is given, so it imports no module
that does.
"""

from __future__ import annotations

from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path
from typing import Protocol

from tools.fuzzcheck.core import Outcome, Settings, outcome, result_line, seconds


@dataclass(frozen=True)
class Harness:
    """A harness the Makefile lists: its name and where its files are."""

    name: str
    program: Path
    key_file: Path
    seeds: Path


@dataclass(frozen=True)
class Run:
    """What one run of libFuzzer left.

    Attributes:
        status: libFuzzer's exit status.
        find: The name of the find file it saved, if any.
        log: Where its output was captured.
        inputs: The folder holding the inputs an explored run added.
    """

    status: int
    find: str | None
    log: Path
    inputs: Path | None


@dataclass(frozen=True)
class Result:
    """A harness's outcome and the line that says it."""

    harness: str
    outcome: Outcome
    line: str


class Edges(Protocol):
    """The calls the flow makes of the world."""

    def pass_key(self, harness: Harness, week: str) -> str:
        """Return the key of the harness's fuzz pass record."""
        ...

    def passed_commit(self, key: str) -> str | None:
        """Return the commit recorded under a pass key, if there is a record."""
        ...

    def corpus(self, harness: str) -> Path | None:
        """Return the harness's fuzz corpus folder, if it has one."""
        ...

    def count_inputs(self, folders: Sequence[Path]) -> int:
        """Return the number of inputs in the folders together."""
        ...

    def empty_finds(self, harness: str) -> Path:
        """Empty and return the harness's folder for finds."""
        ...

    def explore(
        self, harness: Harness, seconds: int, folders: Sequence[Path], finds: Path
    ) -> Run:
        """Search for new inputs for some seconds, over the folders."""
        ...

    def replay(self, harness: Harness, folders: Sequence[Path], finds: Path) -> Run:
        """Run each input of the folders once, searching for none."""
        ...


def run_check(
    settings: Settings,
    week: str,
    harnesses: Sequence[Harness],
    built: set[str],
    edges: Edges,
) -> list[Result]:
    """Explore or replay each harness, in order, and say how each went.

    Args:
        settings: The check's settings.
        week: The ISO week, for the pass keys.
        harnesses: Every harness, in the order to run them.
        built: The names of those that were built.
        edges: The calls this makes of the world.

    Returns:
        One result for each harness, in order. A harness that fails or did not
        build never stops the others.
    """
    commits = {
        harness.name: edges.passed_commit(edges.pass_key(harness, week))
        for harness in harnesses
        if harness.name in built
    }
    explored = {
        name for name, commit in commits.items() if settings.explore_all or not commit
    }
    time = seconds(settings, len(explored))
    results = []
    for harness in harnesses:
        if harness.name not in built:
            found = _outcome(built=False)
        else:
            found = _run(
                harness,
                harness.name in explored,
                time,
                commits[harness.name],
                edges,
            )
        results.append(Result(harness.name, found, result_line(harness.name, found)))
    return results


def _outcome(
    *,
    built: bool = True,
    explored: bool = False,
    time: int = 0,
    run: Run | None = None,
    inputs: int = 0,
    commit: str | None = None,
) -> Outcome:
    return outcome(
        built=built,
        explored=explored,
        seconds=time,
        status=run.status if run else 0,
        find=run.find if run else None,
        merge_error=None,
        inputs=inputs,
        new=0,
        over=False,
        commit=commit,
    )


def _run(
    harness: Harness, explored: bool, time: int, commit: str | None, edges: Edges
) -> Outcome:
    finds = edges.empty_finds(harness.name)
    corpus = edges.corpus(harness.name)
    folders = [harness.seeds, *([corpus] if corpus else [])]
    if explored:
        run = edges.explore(harness, time, folders, finds)
    else:
        run = edges.replay(harness, folders, finds)
    return _outcome(
        explored=explored,
        time=time,
        run=run,
        inputs=edges.count_inputs(folders),
        commit=commit,
    )
