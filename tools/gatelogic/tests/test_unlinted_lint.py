"""Which changed C++ files no lint has seen as they are now.

A write's lint keeps a record while it runs or has findings, and a mark of
the content it found clean (late_lint_mark_clean). A file changed by
anything but a write, as git or a shell does, starts no lint: its old
record goes out of date and is dropped, and the quick checks had passed a
commit whose findings the next full gate found (files-app, 2026-12-30).
"""

from __future__ import annotations

import hashlib
from pathlib import Path

from tools.gatelogic.shell import run_bash

SOURCES = [
    "scripts/on-commit/lib/changes.bash",
    "scripts/on-commit/3-lint/cxx-clang-tidy-late.bash",
]


def _changed(checkout: Path, name: str, text: str) -> Path:
    path = checkout / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return path


def _sum_line(checkout: Path, path: Path) -> str:
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    return f"{digest}  {path.relative_to(checkout)}\n"


def _unlinted(checkout: Path, before: str = "") -> list[str]:
    outcome = run_bash(f"{before}\nlate_lint_unlinted", cwd=checkout, sources=SOURCES)
    assert outcome.status == 0, outcome.output
    return outcome.output.split()


def _record(checkout: Path, line: str, *, status: bool, pid: str = "") -> None:
    record = checkout / "build" / "late-lint" / "lint.test"
    record.mkdir(parents=True)
    (record / "files").write_text(line, encoding="utf-8")
    if status:
        (record / "status").write_text("0\n", encoding="utf-8")
    if pid:
        (record / "pid").write_text(f"{pid}\n", encoding="utf-8")


def test_a_changed_source_no_lint_has_seen_is_unlinted(checkout: Path) -> None:
    _changed(checkout, "src/a.cc", "int a;\n")
    _changed(checkout, "notes.txt", "not c++\n")

    assert _unlinted(checkout) == ["src/a.cc"]


def test_a_source_marked_clean_as_it_is_now_is_linted(checkout: Path) -> None:
    source = _changed(checkout, "src/a.cc", "int a;\n")
    line = _sum_line(checkout, source)

    unlinted = _unlinted(checkout, f"printf '%s' '{line}' | late_lint_mark_clean")

    assert unlinted == []


def test_a_source_changed_since_its_clean_mark_is_unlinted(checkout: Path) -> None:
    source = _changed(checkout, "src/a.cc", "int a;\n")
    line = _sum_line(checkout, source)
    run_bash(
        f"printf '%s' '{line}' | late_lint_mark_clean", cwd=checkout, sources=SOURCES
    )
    source.write_text("int b;\n", encoding="utf-8")

    assert _unlinted(checkout) == ["src/a.cc"]


def test_a_mark_replaces_the_files_older_mark(checkout: Path) -> None:
    source = _changed(checkout, "src/a.cc", "int a;\n")
    first = _sum_line(checkout, source)
    source.write_text("int b;\n", encoding="utf-8")
    second = _sum_line(checkout, source)

    run_bash(
        f"printf '%s' '{first}' | late_lint_mark_clean\n"
        f"printf '%s' '{second}' | late_lint_mark_clean",
        cwd=checkout,
        sources=SOURCES,
    )

    marks = (checkout / "build" / "late-lint" / "clean").read_text(encoding="utf-8")
    assert marks == second


def test_a_record_of_the_content_now_that_ended_covers_it(checkout: Path) -> None:
    # Its findings, if any, are the late lint's to report.
    source = _changed(checkout, "src/a.cc", "int a;\n")
    _record(checkout, _sum_line(checkout, source), status=True)

    assert _unlinted(checkout) == []


def test_a_record_whose_lint_was_stopped_covers_nothing(checkout: Path) -> None:
    # No status and no live process: the late lint removes it unreported.
    source = _changed(checkout, "src/a.cc", "int a;\n")
    _record(checkout, _sum_line(checkout, source), status=False, pid="999999")

    assert _unlinted(checkout) == ["src/a.cc"]


def test_a_record_of_older_content_covers_nothing(checkout: Path) -> None:
    source = _changed(checkout, "src/a.cc", "int a;\n")
    _record(checkout, _sum_line(checkout, source), status=True)
    source.write_text("int b;\n", encoding="utf-8")

    assert _unlinted(checkout) == ["src/a.cc"]
