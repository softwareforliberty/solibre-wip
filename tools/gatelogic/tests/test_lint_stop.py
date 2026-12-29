"""When the gate's C++ lint stops at its first finding, and when it reports
every finding."""

from __future__ import annotations

from pathlib import Path

import pytest

from tools.gatelogic.shell import run_bash

LINT = "scripts/on-commit/3-lint/cxx-clang-tidy.bash"


def _stops(cwd: Path, **env: str) -> bool:
    outcome = run_bash("lint_stops_at_finding", cwd=cwd, sources=[LINT], env=env)
    return outcome.status == 0


def test_a_commits_lint_stops_at_its_first_finding(checkout: Path) -> None:
    assert _stops(checkout, GATE_MODE="commit", ONLY_CHECK="")


def test_the_handoff_gate_on_a_vibe_branch_reports_every_finding(
    checkout: Path, tmp_path: Path
) -> None:
    # On a vibe/ branch a commit runs only the quick checks, so the run of
    # every check is vibes' handoff gate, run in a copy that names the
    # checkout: a finding it left unreported cost the batch another run.
    branched = run_bash("git switch -q -c vibe/task", cwd=checkout)
    assert branched.status == 0, branched.output

    assert not _stops(
        tmp_path,
        GATE_MODE="commit",
        ONLY_CHECK="",
        VIBES_GATE_CHECKOUT=str(checkout),
    )


@pytest.mark.parametrize(
    ("mode", "only"),
    [("commit", "c++ lint"), ("commit", "quick"), ("all", ""), ("static", "")],
)
def test_a_run_but_a_commits_reports_every_finding(
    checkout: Path, mode: str, only: str
) -> None:
    assert not _stops(checkout, GATE_MODE=mode, ONLY_CHECK=only)
