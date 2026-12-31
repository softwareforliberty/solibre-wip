"""The gate's check that git lists a folder's files when a pathspec excludes
some: Apple's git 2.54 (Apple Git-157) printed none, so every rule over such
a listing read no file and passed (2026-12-31)."""

from __future__ import annotations

from pathlib import Path

from tools.gatelogic.shell import run_bash

CHANGES = "scripts/on-commit/lib/changes.bash"

# A git that prints nothing for a listing with an exclude, as Apple's does.
_DROPPING_GIT = """#!/bin/sh
for arg; do
  case "$arg" in
    ':(exclude)'*) exit 0 ;;
  esac
done
exec "{git}" "$@"
"""


def _checkout_with_gate(checkout: Path) -> Path:
    gate = checkout / "scripts" / "on-commit" / "gate.bash"
    gate.parent.mkdir(parents=True)
    gate.write_text("true\n", encoding="utf-8")
    added = run_bash("git add -A && git commit -qm gate", cwd=checkout)
    assert added.status == 0, added.output
    return checkout


def test_a_git_that_lists_with_excludes_passes(checkout: Path) -> None:
    outcome = run_bash(
        "git_lists_with_excludes",
        cwd=_checkout_with_gate(checkout),
        sources=[CHANGES],
    )

    assert outcome.status == 0, outcome.output


def test_a_git_that_drops_files_with_excludes_fails_naming_the_fix(
    checkout: Path, tmp_path: Path
) -> None:
    real_git = run_bash("command -v git", cwd=tmp_path).output.strip()
    fake = tmp_path / "fake-bin"
    fake.mkdir()
    (fake / "git").write_text(_DROPPING_GIT.format(git=real_git), encoding="utf-8")
    (fake / "git").chmod(0o755)

    outcome = run_bash(
        f'PATH="{fake}:$PATH"\ngit_lists_with_excludes',
        cwd=_checkout_with_gate(checkout),
        sources=[CHANGES],
    )

    assert outcome.status != 0, outcome.output
    assert "Homebrew" in outcome.output, outcome.output
