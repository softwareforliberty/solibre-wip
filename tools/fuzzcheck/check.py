"""The runner's flow, from choosing harnesses to their results.

It reaches the world only through the edges it is given, so it imports no module
that does.
"""

from __future__ import annotations

from collections.abc import Callable, Iterable, Sequence
from dataclasses import dataclass
from pathlib import Path
from typing import Protocol

from tools.fuzzcheck.core import (
    Kind,
    Outcome,
    Settings,
    forks,
    outcome,
    records_pass,
    result_line,
    seconds,
)


@dataclass(frozen=True)
class Harness:
    """A harness the Makefile lists: its name and where its files are."""

    name: str
    program: Path
    key_file: Path
    seeds: Path
    header_lists: tuple[Path, ...]
    pins: tuple[Path, ...]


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
class Merge:
    """What the store did with an explored run's new inputs.

    Attributes:
        added: The inputs it added to the fuzz corpus.
        over: Whether the corpus is still over the cap.
        error: The store's message when it kept no corpus, else None.
    """

    added: int
    over: bool
    error: str | None


@dataclass(frozen=True)
class Result:
    """A harness's outcome, the line that says it and the log of its run."""

    harness: str
    outcome: Outcome
    line: str
    log: Path | None

    @property
    def failed(self) -> bool:
        """Whether the harness fails the check."""
        return self.outcome.kind not in (Kind.EXPLORED, Kind.REPLAYED)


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

    def record_pass(self, key: str, commit: str) -> None:
        """Write a fuzz pass record under the key."""
        ...

    def merge(self, harness: Harness, inputs: Path) -> Merge:
        """Merge the inputs into the harness's fuzz corpus."""
        ...

    def explore(
        self,
        harness: Harness,
        seconds: int,
        folders: Sequence[Path],
        finds: Path,
        processes: int = 1,
    ) -> Run:
        """Search for new inputs for some seconds, over the folders.

        With processes over 1, in libFuzzer's fork mode over that many.
        """
        ...

    def replay(self, harness: Harness, folders: Sequence[Path], finds: Path) -> Run:
        """Run each input of the folders once, searching for none."""
        ...


def run_check(
    settings: Settings,
    week: str,
    commit: str,
    harnesses: Sequence[Harness],
    built: set[str],
    edges: Edges,
    map_each: Callable[
        [Callable[[Harness], Result], Sequence[Harness]], Iterable[Result]
    ] = map,
    processors: int = 1,
) -> list[Result]:
    """Explore or replay each harness and say how each went.

    Each harness runs for its whole time, so a map_each that runs several at
    once, one a processor, gives each the same time in less of it; with fewer
    explored than processors, each runs in fork mode over its share of them,
    for as much less time (forks, R5).

    Args:
        settings: The check's settings.
        week: The ISO week, for the pass keys.
        commit: The commit audited, for the pass records.
        harnesses: Every harness, in the order to start them.
        built: The names of those that were built.
        edges: The calls this makes of the world.
        map_each: Maps the check of one harness over them all, in order; the
            built-in map checks one at a time.
        processors: The processors the check may use, which map_each runs
            as many harnesses at once as.

    Returns:
        One result for each harness, in order. A harness that fails or did not
        build never stops the others.
    """
    keys = {
        harness.name: edges.pass_key(harness, week)
        for harness in harnesses
        if harness.name in built
    }
    passed = {name: edges.passed_commit(key) for name, key in keys.items()}
    explored = {name for name, was in passed.items() if settings.explore_all or not was}
    processes = forks(settings, len(explored), processors)
    time = seconds(settings, len(explored), processes)

    def check_one(harness: Harness) -> Result:
        log = None
        if harness.name not in built:
            harness_outcome = _outcome(built=False)
        elif harness.name in explored:
            harness_outcome, log = _explore(
                harness, keys[harness.name], commit, (time, processes), edges
            )
        else:
            harness_outcome, log = _replay(harness, passed[harness.name], edges)
        line = result_line(harness.name, harness_outcome)
        return Result(harness.name, harness_outcome, line, log)

    return list(map_each(check_one, harnesses))


def _outcome(
    *,
    built: bool = True,
    explored: bool = False,
    time: int = 0,
    run: Run | None = None,
    merge: Merge | None = None,
    inputs: int = 0,
    commit: str | None = None,
) -> Outcome:
    return outcome(
        built=built,
        explored=explored,
        seconds=time,
        status=run.status if run else 0,
        find=run.find if run else None,
        merge_error=merge.error if merge else None,
        inputs=inputs,
        new=merge.added if merge else 0,
        over=merge.over if merge else False,
        commit=commit,
    )


def _folders(harness: Harness, edges: Edges) -> list[Path]:
    corpus = edges.corpus(harness.name)
    return [harness.seeds, *([corpus] if corpus else [])]


def _replay(harness: Harness, commit: str | None, edges: Edges) -> tuple[Outcome, Path]:
    finds = edges.empty_finds(harness.name)
    folders = _folders(harness, edges)
    run = edges.replay(harness, folders, finds)
    harness_outcome = _outcome(
        run=run, inputs=edges.count_inputs(folders), commit=commit
    )
    return harness_outcome, run.log


def _explore(
    harness: Harness,
    key: str,
    commit: str,
    how_long: tuple[int, int],
    edges: Edges,
) -> tuple[Outcome, Path]:
    time, processes = how_long
    finds = edges.empty_finds(harness.name)
    run = edges.explore(harness, time, _folders(harness, edges), finds, processes)
    merge = edges.merge(harness, run.inputs) if run.inputs else None
    # Asked again, after the merge, so the corpus counted is the merged one.
    merged_folders = _folders(harness, edges)
    harness_outcome = _outcome(
        explored=True,
        time=time,
        run=run,
        merge=merge,
        inputs=edges.count_inputs(merged_folders),
    )
    if records_pass(harness_outcome):
        edges.record_pass(key, commit)
    return harness_outcome, run.log
