"""The runner's rules as plain functions of plain values.

It imports only modules that describe types and values, so no rule here can read
the environment, the clock, a file or a process.
"""

from __future__ import annotations

from collections.abc import Iterable, Mapping
from dataclasses import dataclass
from datetime import date
from typing import Final

DEFAULT_BUDGET: Final = 600
MIN_PASS_SECONDS: Final = 60
RUN_OPTIONS: Final = ("-timeout=10",)


class SettingsError(ValueError):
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
