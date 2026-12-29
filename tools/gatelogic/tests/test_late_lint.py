"""The late lint report: what it waits for, reports, drops and stops.

A write's lint runs in the background with a record in build/late-lint;
the quick checks and each write's check report it (late_lint_report).
"""

from __future__ import annotations

import hashlib
import subprocess
import time
from pathlib import Path

from tools.gatelogic.shell import run_bash

LATE = "scripts/on-commit/3-lint/cxx-clang-tidy-late.bash"


def _written(folder: Path) -> Path:
    source = folder / "a.cc"
    source.write_text("int a;\n", encoding="utf-8")
    return source


def _record(
    folder: Path,
    written: Path,
    *,
    pid: int | None = None,
    status: int | None = None,
    findings: str = "",
) -> Path:
    """Write a lint's record of the file, as a write's check does."""
    record = folder / "build" / "late-lint" / "lint.test"
    record.mkdir(parents=True)
    name = written.relative_to(folder)
    digest = hashlib.sha256(written.read_bytes()).hexdigest()
    for part in ("files", "inputs"):
        (record / part).write_text(f"{digest}  {name}\n", encoding="utf-8")
    (record / "sources").write_text(f"{name}\n", encoding="utf-8")
    if pid is not None:
        (record / "pid").write_text(f"{pid}\n", encoding="utf-8")
    if status is not None:
        (record / "findings").write_text(findings, encoding="utf-8")
        (record / "status").write_text(f"{status}\n", encoding="utf-8")
    return record


def _ended(process: subprocess.Popen[bytes]) -> bool:
    for _ in range(50):
        if process.poll() is not None:
            return True
        time.sleep(0.1)
    return False


def test_a_report_leaves_the_write_lints_lock_and_its_holder_alone(
    tmp_path: Path, fake_lint: subprocess.Popen[bytes]
) -> None:
    # The lock, a folder beside the records, had been read as a stale
    # record: its holder, the lint running, was stopped, and the findings
    # of every source it linted were lost (2026-12-29).
    _record(tmp_path, _written(tmp_path), pid=fake_lint.pid)
    lock = tmp_path / "build" / "late-lint" / "write-lint.lock"
    lock.mkdir()
    (lock / "pid").write_text(f"{fake_lint.pid}\n", encoding="utf-8")

    outcome = run_bash("late_lint_report 1 strict", cwd=tmp_path, sources=[LATE])

    assert outcome.status == 1
    assert "still linting a.cc after 1 s" in outcome.output
    assert fake_lint.poll() is None
    assert lock.is_dir()


def test_a_report_but_the_quick_checks_leaves_a_running_lint_to_the_gate(
    tmp_path: Path, fake_lint: subprocess.Popen[bytes]
) -> None:
    record = _record(tmp_path, _written(tmp_path), pid=fake_lint.pid)

    outcome = run_bash("late_lint_report 0", cwd=tmp_path, sources=[LATE])

    assert outcome.status == 0
    assert "still linting a.cc: the gate lints it" in outcome.output
    assert record.is_dir()
    assert fake_lint.poll() is None


def test_a_report_prints_an_ended_lints_findings_and_fails(tmp_path: Path) -> None:
    finding = "a.cc:1:5: error: variable 'a' is non-const [check]\n"
    record = _record(tmp_path, _written(tmp_path), status=1, findings=finding)

    outcome = run_bash("late_lint_report 0 strict", cwd=tmp_path, sources=[LATE])

    assert outcome.status == 1
    assert finding.strip() in outcome.output
    assert record.is_dir()


def test_a_clean_lint_leaves_no_record(tmp_path: Path) -> None:
    record = _record(tmp_path, _written(tmp_path), status=0)

    outcome = run_bash("late_lint_report 0 strict", cwd=tmp_path, sources=[LATE])

    assert outcome.status == 0
    assert not record.exists()


def test_the_record_of_a_file_changed_since_is_dropped_and_its_lint_stopped(
    tmp_path: Path, fake_lint: subprocess.Popen[bytes]
) -> None:
    written = _written(tmp_path)
    record = _record(tmp_path, written, pid=fake_lint.pid)
    written.write_text("int b;\n", encoding="utf-8")

    outcome = run_bash("late_lint_report 1 strict", cwd=tmp_path, sources=[LATE])

    assert outcome.status == 0
    assert not record.exists()
    assert _ended(fake_lint)


def test_a_lint_that_is_gone_without_a_status_leaves_no_record(
    tmp_path: Path,
) -> None:
    gone = subprocess.Popen(["true"])  # noqa: S607 - a fixed command
    gone.wait()
    record = _record(tmp_path, _written(tmp_path), pid=gone.pid)

    outcome = run_bash("late_lint_report 1 strict", cwd=tmp_path, sources=[LATE])

    assert outcome.status == 0
    assert not record.exists()
