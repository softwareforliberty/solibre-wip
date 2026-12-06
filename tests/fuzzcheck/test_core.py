"""The runner's rules: settings, time, keys, outcomes and lines."""

from __future__ import annotations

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
