"""An audit's file times, and the audit view it keeps between audits.

Each audit keyed again every unit that changed since the parent's own build
last ran its tests, 5.5 minutes for each of its two test passes with
nothing to compile and no test to run (files-app, 2026-12-29): vibes makes
the audit's worktree afresh, and the view was emptied with it. The view is
now kept, and a record of the tree it was built from decides which files
may take the parent's times.
"""

from __future__ import annotations

import os
import subprocess
from pathlib import Path

import pytest

from tools.gatelogic.shell import Outcome, run_bash

TIMES = "scripts/lib/checkout-times.sh"
RECORD = Path("build/audit-view-sources")
OLD = 1_700_000_000

# The parent's instance_context answer for the child, as docker-names.sh
# gives it: the root, the instance's name, the kind and the tree.
_TAKE = """
instance_context() { printf '%s\\n' "${PARENT}" name "${KIND}" child; }
cd "${CHILD}"
take_parent_times || exit
printf 'keep=%s\\n' "${INSTANCE_KEEP_VIEW:-}"
"""


def _blob(folder: Path, name: str) -> str:
    return subprocess.run(  # noqa: S603 - a fixed command of the test's
        ["git", "hash-object", name],  # noqa: S607
        cwd=folder,
        check=True,
        capture_output=True,
        text=True,
    ).stdout.strip()


@pytest.fixture
def child(checkout: Path) -> Path:
    """Make an audit worktree of the checkout's commit, its files all new."""
    (checkout / "b.txt").write_text("b\n", encoding="utf-8")
    made = run_bash(
        "git add -A && git commit -qm two && git worktree add -q --detach ../child",
        cwd=checkout,
    )
    assert made.status == 0, made.output
    for name in ("a.txt", "b.txt"):
        os.utime(checkout / name, (OLD, OLD))
    return checkout.parent / "child"


def _take(child: Path, kind: str = "audit", **env: str) -> Outcome:
    return run_bash(
        _TAKE,
        cwd=child.parent,
        sources=[TIMES],
        env={
            "PARENT": str(child.parent / "checkout"),
            "CHILD": str(child),
            "KIND": kind,
        }
        | env,
    )


def _record(path: Path, entries: dict[str, str]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"".join(f"{h} {p}\0".encode() for p, h in entries.items()))


def _read(path: Path) -> dict[str, str]:
    entries = path.read_bytes().split(b"\0")[:-1]
    return {p: h for h, _, p in (e.decode().partition(" ") for e in entries)}


def _old(path: Path) -> bool:
    return int(path.stat().st_mtime) == OLD


def test_a_first_audit_empties_the_view_and_records_its_tree_once_open(
    child: Path,
) -> None:
    parent = child.parent / "checkout"
    outcome = _take(child)
    assert outcome.status == 0, outcome.output
    assert "keep=\n" in outcome.output
    assert _old(child / "a.txt")
    assert not (parent / RECORD).exists()
    opened = run_bash(
        'instance_context() { printf "%s\\n" "${PARENT}" name audit child; }\n'
        'cd "${CHILD}" && keep_audit_view_record',
        cwd=child.parent,
        sources=[TIMES],
        env={"PARENT": str(parent), "CHILD": str(child)},
    )
    assert opened.status == 0, opened.output
    assert _read(parent / RECORD) == {
        "a.txt": _blob(child, "a.txt"),
        "b.txt": _blob(child, "b.txt"),
        ".gitignore": _blob(child, ".gitignore"),
    }


def test_the_view_is_kept_when_the_tree_matches_the_record(child: Path) -> None:
    parent = child.parent / "checkout"
    names = ("a.txt", "b.txt", ".gitignore")
    _record(parent / RECORD, {n: _blob(child, n) for n in names})
    outcome = _take(child)
    assert outcome.status == 0, outcome.output
    assert "keep=1\n" in outcome.output
    assert _old(child / "a.txt")
    assert _old(child / "b.txt")


def test_a_file_unlike_the_record_keeps_its_new_time_and_is_marked(
    child: Path,
) -> None:
    parent = child.parent / "checkout"
    _record(
        parent / RECORD,
        {"a.txt": _blob(child, "a.txt"), "b.txt": "0" * 40, ".gitignore": "x"},
    )
    outcome = _take(child)
    assert outcome.status == 0, outcome.output
    assert "keep=1\n" in outcome.output
    assert _old(child / "a.txt")
    assert not _old(child / "b.txt")
    recorded = _read(parent / RECORD)
    assert recorded["b.txt"] == "changed"
    assert recorded["a.txt"] == _blob(child, "a.txt")


def test_a_marked_file_stays_marked_until_the_view_starts_empty(
    child: Path,
) -> None:
    parent = child.parent / "checkout"
    _record(
        parent / RECORD,
        {"a.txt": _blob(child, "a.txt"), "b.txt": "changed", ".gitignore": "x"},
    )
    assert _take(child).status == 0
    assert not _old(child / "b.txt")
    assert _read(parent / RECORD)["b.txt"] == "changed"


def test_a_file_the_record_lacks_is_marked(child: Path) -> None:
    parent = child.parent / "checkout"
    _record(parent / RECORD, {"a.txt": _blob(child, "a.txt")})
    assert _take(child).status == 0
    assert not _old(child / "b.txt")
    assert _read(parent / RECORD)["b.txt"] == "changed"


def test_a_file_edited_in_the_tree_keeps_its_new_time_and_is_marked(
    child: Path,
) -> None:
    parent = child.parent / "checkout"
    names = ("a.txt", "b.txt", ".gitignore")
    _record(parent / RECORD, {n: _blob(child, n) for n in names})
    (child / "b.txt").write_text("edited\n", encoding="utf-8")
    assert _take(child).status == 0
    assert not _old(child / "b.txt")
    assert _read(parent / RECORD)["b.txt"] == "changed"


def test_too_many_differences_start_the_view_empty(child: Path) -> None:
    parent = child.parent / "checkout"
    _record(parent / RECORD, {"a.txt": "changed"})
    outcome = run_bash(
        "AUDIT_VIEW_MOST_CHANGED=1\n" + _TAKE,
        cwd=child.parent,
        sources=[TIMES],
        env={"PARENT": str(parent), "CHILD": str(child), "KIND": "audit"},
    )
    assert outcome.status == 0, outcome.output
    assert "keep=\n" in outcome.output
    assert not (parent / RECORD).exists()
    assert _old(child / "a.txt")


def test_the_times_are_taken_once_a_tree(child: Path) -> None:
    outcome = run_bash(
        _TAKE + 'touch "${CHILD}/a.txt"\ntake_parent_times\n',
        cwd=child.parent,
        sources=[TIMES],
        env={
            "PARENT": str(child.parent / "checkout"),
            "CHILD": str(child),
            "KIND": "audit",
        },
    )
    assert outcome.status == 0, outcome.output
    assert not _old(child / "a.txt")


def test_a_check_all_tree_keeps_no_record(child: Path) -> None:
    parent = child.parent / "checkout"
    outcome = _take(child, kind="check-all")
    assert outcome.status == 0, outcome.output
    assert "keep=\n" in outcome.output
    assert _old(child / "a.txt")
    assert not (parent / "build").exists()
