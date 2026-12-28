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


# Covers: fuzz-memory R5
@pytest.mark.parametrize(
    ("explored", "processors", "processes", "expected"),
    [(1, 10, 10, 60), (4, 10, 2, 75), (16, 10, 1, 60), (1, 1, 1, 600), (3, 8, 2, 100)],
)
def test_fewer_harnesses_than_processors_fork_over_their_share(
    explored: int, processors: int, processes: int, expected: int
) -> None:
    settings = _settings()

    assert core.forks(settings, explored, processors) == processes
    assert core.seconds(settings, explored, processes) == expected


# Covers: fuzz-memory R5, R6
def test_a_set_time_never_forks() -> None:
    assert core.forks(_settings(time=7), 1, 10) == 1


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


# Covers: fuzz-memory R2, fuzz-explore R1
def test_the_pass_texts_hold_the_basis_the_options_the_week_and_the_seeds() -> None:
    texts = core.pass_texts(["build abc123"], ["b", "a"], "2026-W49")
    assert texts[0] == "build abc123"
    assert "week 2026-W49" in texts
    assert f"options {' '.join(core.RUN_OPTIONS)}" in texts
    assert "seed a" in texts
    assert "seed b" in texts


# Covers: fuzz-memory R2
def test_the_run_options_are_the_per_input_timeout() -> None:
    assert core.RUN_OPTIONS == ("-timeout=10",)


# Covers: fuzz-memory R2
def test_the_seed_names_come_sorted_whatever_their_order() -> None:
    first = core.pass_texts(["k"], ["c", "a", "b"], "2026-W49")
    second = core.pass_texts(["k"], ["b", "c", "a"], "2026-W49")
    assert first == second
    assert [t for t in first if t.startswith("seed ")] == [
        "seed a",
        "seed b",
        "seed c",
    ]


# Covers: fuzz-memory R2, fuzz-explore R1
@pytest.mark.parametrize(
    ("basis", "seeds", "week"),
    [
        (["k2"], ["a"], "w"),
        (["k"], ["a", "b"], "w"),
        (["k"], ["a"], "w2"),
        (["k"], [], "w"),
    ],
)
def test_each_part_of_the_pass_key_changes_its_texts(
    basis: list[str], seeds: list[str], week: str
) -> None:
    assert core.pass_texts(basis, seeds, week) != core.pass_texts(["k"], ["a"], "w")


# Covers: fuzz-explore R1
def test_the_source_texts_name_each_source_then_each_pin() -> None:
    assert core.source_texts(["a.cc", "b.h"], ["v/get.sh"]) == [
        "source a.cc",
        "source b.h",
        "pin v/get.sh",
    ]


# Covers: fuzz-explore R4
def test_the_build_texts_name_the_build_key() -> None:
    assert core.build_texts("abc") == ["build abc"]


_ROOT = "/work/checkout"
_CLANG = (
    "build/obj/fuzz/a.o: tests/x/fuzz_a.cc src/y/a.h \\\n"
    "  /usr/include/stdio.h src/y/b.h\n"
    "\n"
    "tests/x/fuzz_a.cc:\n"
    "\n"
    "src/y/a.h:\n"
)


# Covers: fuzz-explore R1, R2
def test_a_clang_header_list_gives_its_checkout_files_sorted() -> None:
    assert core.source_paths([_CLANG], _ROOT) == [
        "src/y/a.h",
        "src/y/b.h",
        "tests/x/fuzz_a.cc",
    ]


# Covers: fuzz-explore R1
def test_escaped_spaces_and_dollars_are_read_back() -> None:
    text = "o.o: dir\\ name/a.h b$$c.h\n"

    assert core.source_paths([text], _ROOT) == ["b$c.h", "dir name/a.h"]


# Covers: fuzz-explore R1
def test_dot_and_dotdot_parts_are_resolved_lexically() -> None:
    text = "o.o: ./a.h x/../b.h x/./y/../../c.h\n"

    assert core.source_paths([text], _ROOT) == ["a.h", "b.h", "c.h"]


# Covers: fuzz-explore R1, R3
def test_an_absolute_path_under_the_root_is_made_relative() -> None:
    text = f"o.o: {_ROOT}/src/a.h {_ROOT}/../other/b.h {_ROOT}2/c.h /usr/x.h\n"

    assert core.source_paths([text], _ROOT) == ["src/a.h"]


# Covers: fuzz-explore R2
def test_a_relative_path_leaving_the_checkout_is_left_out() -> None:
    text = "o.o: ../outside/a.h x/../../b.h in.h\n"

    assert core.source_paths([text], _ROOT) == ["in.h"]


# Covers: fuzz-explore R1
def test_repeats_across_lists_are_given_once() -> None:
    first = "o.o: b.h a.h\n"
    second = "p.o: a.h ./c.h b.h\n"

    assert core.source_paths([first, second], _ROOT) == ["a.h", "b.h", "c.h"]


# Covers: fuzz-explore R4
@pytest.mark.parametrize("text", ["", "\n\n", "just words\n", "o.o x.h\n"])
def test_a_text_with_no_rule_is_an_error(text: str) -> None:
    with pytest.raises(core.HeaderListError):
        core.source_paths([text], _ROOT)


def _facts(**changes: object) -> core.Outcome:
    facts: dict[str, object] = {
        "built": True,
        "explored": True,
        "seconds": 150,
        "status": 0,
        "find": None,
        "merge_error": None,
        "inputs": 40,
        "new": 3,
        "over": False,
        "commit": "abc123def456",
    }
    facts.update(changes)
    return core.outcome(**facts)  # type: ignore[arg-type]


# Covers: fuzz-memory R18
def test_an_explored_harness_says_its_seconds_inputs_and_new_inputs() -> None:
    line = core.result_line("fuzz_icon", _facts())
    assert line == "fuzz_icon: fuzzed 150 s, 40 inputs, 3 new"


# Covers: fuzz-memory R18, R4
def test_a_replayed_harness_says_the_commit_it_passed_at() -> None:
    line = core.result_line("fuzz_icon", _facts(explored=False, new=0))
    assert line == (
        "fuzz_icon: replayed 40 inputs, unchanged since it passed at abc123def456"
    )


# Covers: fuzz-memory R18
def test_a_find_says_where_it_was_kept() -> None:
    line = core.result_line("fuzz_icon", _facts(status=77, find="crash-0a1b"))
    assert line == (
        "fuzz_icon: found a failing input, "
        "kept at build/fuzz-finds/fuzz_icon/crash-0a1b"
    )


# Covers: fuzz-memory R4, R18
def test_a_find_of_a_replay_is_a_find() -> None:
    outcome = _facts(explored=False, status=77, find="leak-0a1b")
    assert outcome.kind is core.Kind.FIND


# Covers: fuzz-memory R18, R22
def test_a_failure_with_no_input_saved_says_so() -> None:
    line = core.result_line("fuzz_icon", _facts(status=1))
    assert line == "fuzz_icon: failed with no input saved"


# Covers: fuzz-memory R14, R18
def test_a_corpus_not_kept_says_the_stores_message() -> None:
    line = core.result_line(
        "fuzz_icon", _facts(merge_error="store: could not merge fuzz_icon's corpus: x")
    )
    assert line == (
        "fuzz_icon: fuzzed 150 s, could not keep its corpus: "
        "store: could not merge fuzz_icon's corpus: x"
    )


# Covers: fuzz-memory R18, R22
def test_a_harness_that_did_not_build_says_so() -> None:
    line = core.result_line("fuzz_icon", _facts(built=False))
    assert line == "fuzz_icon: did not build"


# Covers: fuzz-memory R12, R18
def test_only_an_explored_or_find_line_takes_the_over_16_mib_suffix() -> None:
    suffix = ", over 16 MiB"
    assert core.result_line("h", _facts(over=True)).endswith(suffix)
    find = _facts(over=True, status=1, find="crash-1")
    assert core.result_line("h", find).endswith(suffix)
    for other in (
        _facts(over=True, explored=False),
        _facts(over=True, status=1),
        _facts(over=True, merge_error="m"),
        _facts(over=True, built=False),
    ):
        assert not core.result_line("h", other).endswith(suffix)
    assert not core.result_line("h", _facts()).endswith(suffix)


_CONDITIONS: list[tuple[core.Kind, dict[str, object]]] = [
    (core.Kind.NOT_BUILT, {"built": False}),
    (core.Kind.FIND, {"status": 1, "find": "crash-1"}),
    (core.Kind.FAILED, {"status": 1}),
    (core.Kind.NOT_KEPT, {"merge_error": "m"}),
]
_PAIRS = [
    (first, second)
    for first in range(len(_CONDITIONS))
    for second in range(first + 1, len(_CONDITIONS))
]


# Covers: fuzz-memory R18, R22
@pytest.mark.parametrize(("first", "second"), _PAIRS)
def test_of_two_outcomes_that_apply_the_first_in_the_order_is_chosen(
    first: int, second: int
) -> None:
    changes = {**_CONDITIONS[second][1], **_CONDITIONS[first][1]}
    assert _facts(**changes).kind is _CONDITIONS[first][0]


# Covers: fuzz-memory R18
@pytest.mark.parametrize(("kind", "changes"), _CONDITIONS)
def test_each_outcome_is_chosen_alone(
    kind: core.Kind, changes: dict[str, object]
) -> None:
    assert _facts(**changes).kind is kind


# Covers: fuzz-memory R18
def test_a_clean_run_is_explored_or_replayed() -> None:
    assert _facts().kind is core.Kind.EXPLORED
    assert _facts(explored=False).kind is core.Kind.REPLAYED


# Covers: fuzz-memory R3
@pytest.mark.parametrize(
    ("seconds", "recorded"), [(60, True), (59, False), (600, True)]
)
def test_an_explored_pass_is_recorded_from_a_minute(
    seconds: int, recorded: bool
) -> None:
    result = _facts(seconds=seconds)
    assert core.records_pass(result) is recorded


# Covers: fuzz-memory R3, R4, R14
@pytest.mark.parametrize(
    "changes",
    [
        {"status": 1, "find": "crash-1"},
        {"merge_error": "m"},
        {"explored": False},
        {"status": 1},
        {"built": False},
    ],
)
def test_no_pass_is_recorded_with_a_find_or_a_lost_corpus_or_a_replay(
    changes: dict[str, object],
) -> None:
    assert core.records_pass(_facts(**changes)) is False
