"""The runner's rules as plain functions of plain values.

It imports only modules that describe types and values, so no rule here can read
the environment, the clock, a file or a process.
"""

from __future__ import annotations

from collections.abc import Iterable, Mapping, Sequence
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


def forks(settings: Settings, explored: int, processors: int) -> int:
    """Return how many processes each explored harness runs in (R5).

    With the time shared out of the budget and fewer harnesses explored than
    processors, each runs in libFuzzer's fork mode over its share of them: a
    lone explored harness ran 600 s on one processor while the rest idled.

    Args:
        settings: The check's settings.
        explored: The number of harnesses explored in this check.
        processors: The processors the check may use.

    Returns:
        The processes, 1 for a set time or as many harnesses as processors.
    """
    if settings.time is not None:
        return 1
    return max(1, processors // max(explored, 1))


def seconds(settings: Settings, explored: int, processes: int = 1) -> int:
    """Return the seconds each explored harness runs.

    Args:
        settings: The check's settings.
        explored: The number of harnesses explored in this check.
        processes: The processes each runs in (forks), which share its part of
            the budget.

    Returns:
        The set time, or an equal share of the budget over the processes, at
        least a minute.
    """
    if settings.time is not None:
        return settings.time
    share = settings.budget // max(explored, 1) // max(processes, 1)
    return max(MIN_PASS_SECONDS, share)


def iso_week(day: date) -> str:
    """Return the ISO week of a day, such as 2026-W49."""
    year, week, _ = day.isocalendar()
    return f"{year}-W{week:02d}"


class HeaderListError(FuzzCheckError):
    """A header list that is not in the compiler's dependency format."""


def _words(line: str) -> list[str]:
    """Split a make rule's line into words, undoing the compiler's escapes."""
    words: list[str] = []
    word = ""
    at = 0
    while at < len(line):
        pair = line[at : at + 2]
        if line[at] in " \t":
            if word:
                words.append(word)
            word = ""
            at += 1
        elif pair in ("\\ ", "\\#"):
            word += pair[1]
            at += 2
        elif pair == "$$":
            word += "$"
            at += 2
        else:
            word += line[at]
            at += 1
    return [*words, word] if word else words


def _prerequisites(text: str) -> list[str]:
    """Return every prerequisite of every rule in a header list's text."""
    found: list[str] = []
    rules = 0
    for line in text.replace("\\\n", " ").splitlines():
        words = _words(line)
        if not words:
            continue
        colon = next((i for i, word in enumerate(words) if word.endswith(":")), None)
        if colon is None:
            raise HeaderListError(f"not a make rule: '{line}'")
        rules += 1
        found += words[colon + 1 :]
    if rules == 0:
        raise HeaderListError("a header list with no rule")
    return found


def _within(path: str, root: tuple[str, ...]) -> str | None:
    """Return a path relative to the root, or None when it lies outside it."""
    absolute = path.startswith("/")
    parts: list[str] = []
    for part in path.split("/"):
        if part in ("", "."):
            continue
        if part != "..":
            parts.append(part)
        elif parts:
            parts.pop()
        elif not absolute:
            return None
    if absolute:
        if tuple(parts[: len(root)]) != root:
            return None
        parts = parts[len(root) :]
    return "/".join(parts) or None


def source_paths(header_lists: Sequence[str], root: str) -> list[str]:
    """Return the checkout files the header lists name.

    Args:
        header_lists: The texts of the header lists, in the compiler's
            dependency format: make rules, with backslash-newline
            continuations, a backslash before a space and `$$` for a dollar.
        root: The checkout's folder, an absolute path.

    Returns:
        Each file under the root that any rule names, by its path relative
        to the root with `.` and `..` resolved, without repeats, sorted.

    Raises:
        HeaderListError: If a text holds no rule.
    """
    root_parts = tuple(part for part in root.split("/") if part)
    paths = {
        relative
        for text in header_lists
        for path in _prerequisites(text)
        if (relative := _within(path, root_parts)) is not None
    }
    return sorted(paths)


def source_texts(paths: Iterable[str], pins: Iterable[str]) -> list[str]:
    """Return the texts of a pass key that stands for the harness's sources.

    Args:
        paths: The source files, relative to the checkout.
        pins: The pin files of the libraries it links.

    Returns:
        A text for each source, then one for each pin file.
    """
    return [*(f"source {path}" for path in paths), *(f"pin {pin}" for pin in pins)]


def build_texts(build_key: str) -> list[str]:
    """Return the text of a pass key that stands for the harness's build."""
    return [f"build {build_key}"]


def pass_texts(basis: Sequence[str], seed_names: Iterable[str], week: str) -> list[str]:
    """Return the texts of a harness's pass key, besides its files' bytes.

    Args:
        basis: What the key stands on: `source_texts` or `build_texts`.
        seed_names: The names of the files of its seed corpus.
        week: The ISO week, from iso_week.

    Returns:
        The basis, then a text for the options and one for the week, then
        one for each seed name in sorted order.
    """
    return [
        *basis,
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
