"""The runner's rules: settings, time, keys, outcomes and lines."""

from __future__ import annotations

from datetime import date

import pytest

from tools.fuzzcheck import core


# Covers: fuzz-memory R5, R7, R8
@pytest.mark.parametrize("env", [{}, {"FUZZ_TIME": "", "FUZZ_BUDGET": ""}])
def test_unset_and_empty_settings_take_their_defaults(env: dict[str, str]) -> None:
    assert core.parse_settings(env) == core.Settings(
        explore_all=False, budget=core.DEFAULT_BUDGET, time=None
    )


# Covers: fuzz-memory R5
def test_the_default_budget_is_600_seconds() -> None:
    assert core.DEFAULT_BUDGET == 600


# Covers: fuzz-memory R1, R7
@pytest.mark.parametrize(
    ("value", "expected"), [("", False), ("0", False), ("1", True)]
)
def test_fuzz_all_is_zero_or_one(value: str, expected: bool) -> None:
    assert core.parse_settings({"FUZZ_ALL": value}).explore_all is expected


# Covers: fuzz-memory R7
@pytest.mark.parametrize("value", ["2", "abc", " 1", "-1", "true"])
def test_any_other_fuzz_all_is_a_settings_error(value: str) -> None:
    with pytest.raises(core.SettingsError) as raised:
        core.parse_settings({"FUZZ_ALL": value})
    assert str(raised.value) == f"FUZZ_ALL must be 0 or 1, not '{value}'"


# Covers: fuzz-memory R5, R6, R7
@pytest.mark.parametrize("name", ["FUZZ_BUDGET", "FUZZ_TIME"])
@pytest.mark.parametrize("value", ["1", "2", "60", "100000"])
def test_a_whole_number_of_seconds_is_kept(name: str, value: str) -> None:
    settings = core.parse_settings({name: value})
    assert (settings.budget if name == "FUZZ_BUDGET" else settings.time) == int(value)


# Covers: fuzz-memory R7
@pytest.mark.parametrize("name", ["FUZZ_BUDGET", "FUZZ_TIME"])
@pytest.mark.parametrize("value", ["0", "abc", " 5", "5 ", "-1", "1.5", "٣"])
def test_anything_but_a_whole_number_of_at_least_one_is_a_settings_error(
    name: str, value: str
) -> None:
    with pytest.raises(core.SettingsError) as raised:
        core.parse_settings({name: value})
    assert str(raised.value) == (
        f"{name} must be a whole number of seconds, not '{value}'"
    )


# Covers: fuzz-memory R6, R7
def test_a_bad_budget_is_an_error_even_when_the_time_is_set() -> None:
    with pytest.raises(core.SettingsError) as raised:
        core.parse_settings({"FUZZ_TIME": "60", "FUZZ_BUDGET": "abc"})
    assert str(raised.value) == (
        "FUZZ_BUDGET must be a whole number of seconds, not 'abc'"
    )


def _settings(
    *, budget: int = core.DEFAULT_BUDGET, time: int | None = None
) -> core.Settings:
    return core.Settings(explore_all=False, budget=budget, time=time)


# Covers: fuzz-memory R5
@pytest.mark.parametrize(
    ("explored", "expected"), [(1, 600), (4, 150), (16, 60), (0, 600), (7, 85)]
)
def test_the_default_budget_is_shared_equally_and_rounded_down(
    explored: int, expected: int
) -> None:
    assert core.seconds(_settings(), explored) == expected


# Covers: fuzz-memory R5
@pytest.mark.parametrize(
    ("budget", "explored", "expected"),
    [(30, 1, 60), (100, 4, 60), (120, 2, 60), (119, 2, 60), (121, 2, 60)],
)
def test_a_share_under_the_floor_is_the_floor(
    budget: int, explored: int, expected: int
) -> None:
    assert core.seconds(_settings(budget=budget), explored) == expected


# Covers: fuzz-memory R6
@pytest.mark.parametrize("explored", [1, 4, 16])
def test_a_set_time_is_each_harness_s_time_whatever_the_budget(
    explored: int,
) -> None:
    assert core.seconds(_settings(budget=5000, time=7), explored) == 7


# Covers: fuzz-memory R2
@pytest.mark.parametrize(
    ("day", "week"),
    [
        (date(2026, 12, 6), "2026-W49"),
        (date(2026, 12, 31), "2026-W53"),
        (date(2027, 1, 3), "2026-W53"),
        (date(2027, 1, 4), "2027-W01"),
        (date(2024, 12, 30), "2025-W01"),
        (date(2026, 1, 5), "2026-W02"),
    ],
)
def test_the_iso_week_is_the_iso_year_and_a_two_digit_week(
    day: date, week: str
) -> None:
    assert core.iso_week(day) == week


# Covers: fuzz-memory R2
def test_the_pass_texts_hold_the_build_key_the_options_the_week_and_the_seeds() -> None:
    texts = core.pass_texts("abc123", ["b", "a"], "2026-W49")
    assert "build abc123" in texts
    assert "week 2026-W49" in texts
    assert f"options {' '.join(core.RUN_OPTIONS)}" in texts
    assert "seed a" in texts
    assert "seed b" in texts


# Covers: fuzz-memory R2
def test_the_run_options_are_the_per_input_timeout() -> None:
    assert core.RUN_OPTIONS == ("-timeout=10",)


# Covers: fuzz-memory R2
def test_the_seed_names_come_sorted_whatever_their_order() -> None:
    first = core.pass_texts("k", ["c", "a", "b"], "2026-W49")
    second = core.pass_texts("k", ["b", "c", "a"], "2026-W49")
    assert first == second
    assert [t for t in first if t.startswith("seed ")] == [
        "seed a",
        "seed b",
        "seed c",
    ]


# Covers: fuzz-memory R2
@pytest.mark.parametrize(
    ("build_key", "seeds", "week"),
    [("k2", ["a"], "w"), ("k", ["a", "b"], "w"), ("k", ["a"], "w2"), ("k", [], "w")],
)
def test_each_part_of_the_pass_key_changes_its_texts(
    build_key: str, seeds: list[str], week: str
) -> None:
    assert core.pass_texts(build_key, seeds, week) != core.pass_texts("k", ["a"], "w")
