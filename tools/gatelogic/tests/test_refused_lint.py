"""The list of the sources the gate's C++ lint refused, and the quick
checks' lint of them until they lint clean.

A fixer left one finding of a handoff gate's lint in a file it never
opened, and the next handoff gate refused at it 27 minutes in (files-app,
2026-12-29): the quick checks lint only the files a builder writes.
"""

from __future__ import annotations

from pathlib import Path

import pytest

from tools.gatelogic.shell import Outcome, run_bash

LINT = "scripts/on-commit/3-lint/cxx-clang-tidy.bash"
MODES = "scripts/on-commit/lib/modes.bash"
LISTED = Path("build/lint-refused")

# A lint whose pool reported each source's status, as the gate's c++ lint
# keeps the list after it.
_NOTE = """
declare -A statuses=({statuses})
lint_note_refused statuses
"""


def _sources(folder: Path, *names: str) -> None:
    for name in names:
        (folder / name).write_text("int a;\n", encoding="utf-8")


def _listed(folder: Path, *names: str) -> None:
    (folder / LISTED).parent.mkdir(parents=True, exist_ok=True)
    (folder / LISTED).write_text("".join(f"{n}\n" for n in names), encoding="utf-8")


def _list_of(folder: Path) -> list[str]:
    path = folder / LISTED
    return path.read_text(encoding="utf-8").split() if path.exists() else []


def _note(folder: Path, statuses: str, **env: str) -> Outcome:
    return run_bash(
        _NOTE.format(statuses=statuses), cwd=folder, sources=[LINT], env=env
    )


def test_the_pools_source_lines_set_each_status_and_are_no_finding(
    tmp_path: Path,
) -> None:
    report = (
        "@@group 1 0 5\n"
        "a.cc:1:5: warning: a note [check]\n"
        "@@source 0 src/a.cc\n"
        "@@source 1 src/b c.cc\n"
    )
    outcome = run_bash(
        "declare -a names=([1]=group)\n"
        "declare -A statuses=()\n"
        'report_lint_groups names statuses <<<"${REPORT}"\n'
        "printf 'status %s=%s\\n' src/a.cc \"${statuses[src/a.cc]}\" "
        "'src/b c.cc' \"${statuses[src/b c.cc]}\"",
        cwd=tmp_path,
        sources=[LINT],
        env={"REPORT": report},
    )

    assert outcome.status == 0, outcome.output
    assert "a note" in outcome.output
    assert "@@source" not in outcome.output
    assert "status src/a.cc=0" in outcome.output
    assert "status src/b c.cc=1" in outcome.output


def test_a_lint_adds_what_it_refused_and_drops_what_it_found_clean(
    tmp_path: Path,
) -> None:
    _sources(tmp_path, "fixed.cc", "failing.cc", "unlinted.cc", "new.cc")
    _listed(tmp_path, "fixed.cc", "failing.cc", "unlinted.cc", "deleted.cc")

    outcome = _note(
        tmp_path,
        "[fixed.cc]=0 [failing.cc]=1 [unlinted.cc]=75 [new.cc]=1",
        LINT_NOTES_REFUSED="1",
    )

    assert outcome.status == 0, outcome.output
    assert _list_of(tmp_path) == ["failing.cc", "new.cc", "unlinted.cc"]


@pytest.mark.parametrize(
    "env",
    [
        pytest.param({}, id="a write's lint"),
        pytest.param(
            {"LINT_NOTES_REFUSED": "1", "VIBES_RULES_BITE": "1"},
            id="a rules-bite proof",
        ),
    ],
)
def test_a_lint_but_the_gates_keeps_no_list(
    tmp_path: Path, env: dict[str, str]
) -> None:
    _sources(tmp_path, "a.cc")

    _note(tmp_path, "[a.cc]=1", **env)

    assert _list_of(tmp_path) == []


def test_a_gate_copy_keeps_the_list_in_the_checkout_it_copies(
    tmp_path: Path,
) -> None:
    checkout = tmp_path / "checkout"
    copy = tmp_path / "copy"
    checkout.mkdir()
    copy.mkdir()
    _sources(checkout, "a.cc")
    _sources(copy, "a.cc")

    _note(
        copy,
        "[a.cc]=1",
        LINT_NOTES_REFUSED="1",
        VIBES_GATE_CHECKOUT=str(checkout),
    )

    assert _list_of(checkout) == ["a.cc"]
    assert _list_of(copy) == []


# The quick check, with check() standing in for the lint it would run.
_QUICK = """
check() { printf 'lints:'; printf ' %s' "${@:3}"; printf '\\n'; }
QUICK_PASSED=''
ONLY_RAN=''
ONLY_CHECK="${ONLY}"
check_refused_lint
"""


def _quick(folder: Path, only: str) -> str:
    return run_bash(
        _QUICK, cwd=folder, sources=[MODES, LINT], env={"ONLY": only}
    ).output


def test_a_quick_run_lints_the_refused_sources_the_checkout_holds(
    tmp_path: Path,
) -> None:
    _sources(tmp_path, "a.cc", "b.cc")
    _listed(tmp_path, "a.cc", "deleted.cc", "b.cc")

    assert "lints: a.cc b.cc\n" in _quick(tmp_path, "quick")


@pytest.mark.parametrize(
    ("only", "listed"),
    [
        pytest.param("", True, id="a run of every check"),
        pytest.param("c++ format", True, id="--only another check"),
        pytest.param("quick", False, id="nothing refused"),
    ],
)
def test_the_refused_lint_runs_only_in_a_quick_run_with_something_to_lint(
    tmp_path: Path, only: str, *, listed: bool
) -> None:
    _sources(tmp_path, "a.cc")
    if listed:
        _listed(tmp_path, "a.cc")

    assert "lints:" not in _quick(tmp_path, only)
