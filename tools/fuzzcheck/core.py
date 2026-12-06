"""The runner's rules as plain functions of plain values.

It imports only modules that describe types and values, so no rule here can read
the environment, the clock, a file or a process.
"""

from __future__ import annotations

from collections.abc import Iterable, Mapping
from dataclasses import dataclass
from datetime import date
from enum import Enum
from typing import Final

DEFAULT_BUDGET: Final = 600
MIN_PASS_SECONDS: Final = 60
RUN_OPTIONS: Final = ("-timeout=10",)


class FuzzCheckError(Exception):
    """The base of the errors the fuzz check reports as one `fuzz:` line."""


class SettingsError(FuzzCheckError, ValueError):
    """A setting of the fuzz check that is not valid."""


@dataclass(frozen=True)
class Settings:
    """The fuzz check's settings.

    Attributes:
        explore_all: Explore every harness, not only those without a pass.
        budget: Seconds shared by the explored harnesses.
        time: Seconds each explored harness runs, or None to share the budget.
    """

    explore_all: bool
    budget: int
    time: int | None


def _seconds_setting(env: Mapping[str, str], name: str) -> int | None:
    value = env.get(name, "")
    if value == "":
        return None
    if not (value.isascii() and value.isdigit()) or int(value) < 1:
        raise SettingsError(f"{name} must be a whole number of seconds, not '{value}'")
    return int(value)


def parse_settings(env: Mapping[str, str]) -> Settings:
    """Read the three settings from the audit's environment.

    Args:
        env: The environment's variables.

    Returns:
        The settings, with their defaults for unset and empty variables.

    Raises:
        SettingsError: If a variable has a value that is not valid.
    """
    all_value = env.get("FUZZ_ALL", "")
    if all_value not in ("", "0", "1"):
        raise SettingsError(f"FUZZ_ALL must be 0 or 1, not '{all_value}'")
    budget = _seconds_setting(env, "FUZZ_BUDGET")
    return Settings(
        explore_all=all_value == "1",
        budget=DEFAULT_BUDGET if budget is None else budget,
        time=_seconds_setting(env, "FUZZ_TIME"),
    )


def seconds(settings: Settings, explored: int) -> int:
    """Return the seconds each explored harness runs.

    Args:
        settings: The check's settings.
        explored: The number of harnesses explored in this check.

    Returns:
        The set time, or an equal share of the budget, at least a minute.
    """
    if settings.time is not None:
        return settings.time
    return max(MIN_PASS_SECONDS, settings.budget // max(explored, 1))


def iso_week(day: date) -> str:
    """Return the ISO week of a day, such as 2026-W49."""
    year, week, _ = day.isocalendar()
    return f"{year}-W{week:02d}"


def pass_texts(build_key: str, seed_names: Iterable[str], week: str) -> list[str]:
    """Return the texts of a harness's pass key, besides its seeds' bytes.

    Args:
        build_key: The key of the harness's program in the store.
        seed_names: The names of the files of its seed corpus.
        week: The ISO week, from iso_week.

    Returns:
        One text for each part of the key, the seed names in sorted order.
    """
    return [
        f"build {build_key}",
        f"options {' '.join(RUN_OPTIONS)}",
        f"week {week}",
        *(f"seed {name}" for name in sorted(seed_names)),
    ]


class Kind(Enum):
    """What happened to a harness, in the order a result line prefers."""

    NOT_BUILT = "not built"
    FIND = "find"
    FAILED = "failed"
    NOT_KEPT = "corpus not kept"
    EXPLORED = "explored"
    REPLAYED = "replayed"


@dataclass(frozen=True)
class Outcome:
    """A harness's result, with the numbers its line needs."""

    kind: Kind
    seconds: int = 0
    inputs: int = 0
    new: int = 0
    over: bool = False
    commit: str = ""
    find: str = ""
    message: str = ""


def outcome(
    *,
    built: bool,
    explored: bool,
    seconds: int,
    status: int,
    find: str | None,
    merge_error: str | None,
    inputs: int,
    new: int,
    over: bool,
    commit: str | None,
) -> Outcome:
    """Choose a harness's outcome from what happened to it.

    Args:
        built: Whether the harness was built.
        explored: Whether it was explored, not replayed.
        seconds: Seconds it was explored for.
        status: libFuzzer's exit status.
        find: The name of the find file saved, if any.
        merge_error: The store's message when it kept no corpus, if any.
        inputs: Inputs of the seed corpus and fuzz corpus together.
        new: Inputs the merge added.
        over: Whether the fuzz corpus is over the cap after the merge.
        commit: The commit its pass was recorded at, if replayed.

    Returns:
        The first that applies of: not built, a find, a failure with no
        input saved, a corpus not kept, then explored or replayed.
    """
    if not built:
        return Outcome(Kind.NOT_BUILT)
    if find:
        return Outcome(Kind.FIND, over=over, find=find)
    if status != 0:
        return Outcome(Kind.FAILED)
    if merge_error is not None:
        return Outcome(Kind.NOT_KEPT, seconds=seconds, message=merge_error)
    if explored:
        return Outcome(
            Kind.EXPLORED, seconds=seconds, inputs=inputs, new=new, over=over
        )
    return Outcome(Kind.REPLAYED, inputs=inputs, commit=commit or "")


_OVER_SUFFIX: Final = ", over 16 MiB"


def result_line(harness: str, result: Outcome) -> str:
    """Return the one line the fuzz check prints for a harness."""
    suffix = _OVER_SUFFIX if result.over else ""
    match result.kind:
        case Kind.NOT_BUILT:
            return f"{harness}: did not build"
        case Kind.FIND:
            where = f"build/fuzz-finds/{harness}/{result.find}"
            return f"{harness}: found a failing input, kept at {where}{suffix}"
        case Kind.FAILED:
            return f"{harness}: failed with no input saved"
        case Kind.NOT_KEPT:
            return (
                f"{harness}: fuzzed {result.seconds} s, "
                f"could not keep its corpus: {result.message}"
            )
        case Kind.EXPLORED:
            return (
                f"{harness}: fuzzed {result.seconds} s, "
                f"{result.inputs} inputs, {result.new} new{suffix}"
            )
        case Kind.REPLAYED:
            return (
                f"{harness}: replayed {result.inputs} inputs, "
                f"unchanged since it passed at {result.commit}"
            )


def records_pass(result: Outcome) -> bool:
    """Say whether a harness's pass is recorded in the store.

    Args:
        result: The harness's outcome.

    Returns:
        True for an explored run of at least a minute that found nothing and
        whose corpus was kept; replays and shorter runs record none.
    """
    return result.kind is Kind.EXPLORED and result.seconds >= MIN_PASS_SECONDS
