"""The gate's modes: which quick checks run in the background, and when a
quick run's pass lets a commit's run skip its checks."""

from __future__ import annotations

from pathlib import Path

import pytest

from tools.gatelogic.shell import run_bash

MODES = "scripts/on-commit/lib/modes.bash"

# A quick run that passes, as the gate records it, then a commit's run on the
# same checkout, which says whether it may skip the checks the quick run did.
_QUICK_RUN_THEN_COMMIT = """
ONLY_CHECK=quick
GATE_MODE=commit
note_quick_start
record_quick_pass 0
ONLY_CHECK=''
{between}
note_quick_passed
printf 'skips=%s\\n' "${{QUICK_PASSED}}"
"""


def _commit_after_quick_run(checkout: Path, between: str) -> str:
    outcome = run_bash(
        _QUICK_RUN_THEN_COMMIT.format(between=between),
        cwd=checkout,
        sources=[MODES],
    )
    return outcome.output


@pytest.mark.parametrize(
    ("only", "name", "in_background"),
    [
        ("quick", "c++ format", True),
        ("quick", "c++ static analysis", True),
        ("quick", "api docs", False),
        ("quick", "step imports", False),
        ("", "c++ format", False),
    ],
)
def test_a_quick_run_starts_only_the_read_only_checks_in_the_background(
    tmp_path: Path, only: str, name: str, *, in_background: bool
) -> None:
    outcome = run_bash(
        f"ONLY_CHECK='{only}'\nquick_in_background '{name}'",
        cwd=tmp_path,
        sources=[MODES],
    )

    assert (outcome.status == 0) == in_background, outcome.output


def test_a_commit_skips_the_checks_a_quick_run_passed_on_its_tree(
    checkout: Path,
) -> None:
    output = _commit_after_quick_run(checkout, "")

    assert "skips=1" in output, output


def test_a_commit_checks_a_tree_changed_since_the_quick_run(checkout: Path) -> None:
    output = _commit_after_quick_run(checkout, "printf 'b\\n' >a.txt")

    assert "skips=\n" in output, output


def test_a_rules_bite_proof_never_takes_a_quick_runs_pass(checkout: Path) -> None:
    # A proof holds its breach unstaged in a copy whose tree a quick run had
    # passed: taking the pass, it reported a rule that bites as missed
    # (2026-12-29).
    output = _commit_after_quick_run(checkout, "VIBES_RULES_BITE=1")

    assert "skips=\n" in output, output


_LINE_RULE = "scripts/on-commit/1-rules/lib/check-lines.sh"


def _rule_skips(checkout: Path, *, docs_only: bool, rule: str) -> bool:
    (checkout / "notes.md").write_text("notes\n", encoding="utf-8")
    outcome = run_bash(
        f"DOCS_ONLY={'1' if docs_only else ''}\nremember_changes\n"
        f"rule_reads_no_change {rule}",
        cwd=checkout,
        sources=["scripts/on-commit/lib/changes.bash", MODES],
    )
    return outcome.status == 0


def test_a_documents_commit_skips_a_line_rule_over_files_it_left_alone(
    checkout: Path,
) -> None:
    # Commits of Markdown alone ran every boundary rule, 18 to 34 s of a
    # light gate, though a line rule finds nothing new in files that did not
    # change (2026-12-30).
    assert _rule_skips(checkout, docs_only=True, rule=f"{_LINE_RULE} r9 a.txt")


def test_a_documents_commit_runs_a_line_rule_over_a_changed_file(
    checkout: Path,
) -> None:
    assert not _rule_skips(
        checkout, docs_only=True, rule=f"{_LINE_RULE} old-names a.txt notes.md"
    )


def test_a_documents_commit_runs_a_rule_that_is_no_line_rule(
    checkout: Path,
) -> None:
    assert not _rule_skips(
        checkout,
        docs_only=True,
        rule="scripts/on-commit/1-rules/lib/check-bundles.sh",
    )


def test_a_commit_of_code_runs_every_rule(checkout: Path) -> None:
    assert not _rule_skips(checkout, docs_only=False, rule=f"{_LINE_RULE} r9 a.txt")
