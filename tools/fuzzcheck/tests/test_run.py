"""The real runner, end to end: a fake make over a tiny compiled harness."""

from __future__ import annotations

import os
import re
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

import pytest

from tools.fuzzcheck.check import Harness
from tools.fuzzcheck.core import iso_week
from tools.fuzzcheck.store import Store

_REPO = Path(__file__).resolve().parents[3]
_COMMIT = "abc123def456"

# The fake answers the listing goal with the file FAKE_LISTING holds, and the
# build goal by writing the one harness's name to the file after FUZZ_BUILT=.
_FAKE_MAKE = """#!/bin/sh
for arg in "$@"; do
  case "$arg" in
    FUZZ_BUILT=*) built="${arg#FUZZ_BUILT=}" ;;
    _print-fuzz-harnesses) cat "$FAKE_LISTING"; exit 0 ;;
  esac
done
echo fuzz_a >"$built"
"""


class Project:
    """A working folder with a fake make, a harness, its seeds and a store."""

    def __init__(self, folder: Path, program: Path, **seeds: str) -> None:
        self.work = folder / "work"
        self.store = folder / "store"
        self.scratch = folder / "scratch"
        for path in (self.work, self.scratch, folder / "bin"):
            path.mkdir()
        make = folder / "bin" / "make"
        make.write_text(_FAKE_MAKE, encoding="utf-8")
        make.chmod(0o755)
        seed_folder = folder / "seeds"
        seed_folder.mkdir()
        for name, text in seeds.items():
            (seed_folder / name).write_text(text, encoding="utf-8")
        key_file = folder / "program.key"
        header_list = folder / "unit.d"
        key_file.write_text("build-1\n", encoding="utf-8")
        self.harness = Harness(
            "fuzz_a", program, key_file, seed_folder, (header_list,), ()
        )
        listing = folder / "listing"
        listing.write_text(
            f"fuzz_a {program} {key_file} {seed_folder} {header_list}\n",
            encoding="utf-8",
        )
        self.env = {
            **{k: v for k, v in os.environ.items() if not k.startswith("FUZZ_")},
            "PATH": f"{folder / 'bin'}{os.pathsep}{os.environ['PATH']}",
            "PYTHONPATH": str(_REPO),
            "FAKE_LISTING": str(listing),
        }

    def run(self, **settings: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(  # noqa: S603 - this repository's own module
            [
                *(sys.executable, "-m", "tools.fuzzcheck"),
                *("--store", str(self.store), "--commit", _COMMIT),
            ],
            check=False,
            text=True,
            capture_output=True,
            cwd=self.work,
            env={**self.env, **settings},
        )

    def record_pass(self) -> None:
        """Record a pass for the harness, as an explored run of a minute would."""
        week = iso_week(datetime.now(tz=timezone.utc).date())
        edge = Store(self.store, self.scratch)
        edge.record_pass(edge.pass_key(self.harness, week), _COMMIT)


@pytest.mark.subprocess
def test_an_explored_harness_is_merged_into_the_store_and_its_line_printed(
    safe_program: Path, tmp_path: Path
) -> None:
    project = Project(tmp_path, safe_program, one="a", two="q")

    done = project.run(FUZZ_TIME="3")

    assert done.returncode == 0, done.stderr
    assert re.fullmatch(r"fuzz_a: fuzzed 3 s, \d+ inputs, [1-9]\d* new\n", done.stdout)
    corpus = Store(project.store, project.scratch).corpus("fuzz_a")
    assert corpus is not None
    assert any(corpus.iterdir())
    assert list((project.work / "build" / "fuzz-finds" / "fuzz_a").iterdir()) == []


@pytest.mark.subprocess
def test_a_harness_with_a_pass_is_replayed_and_changes_nothing(
    safe_program: Path, tmp_path: Path
) -> None:
    project = Project(tmp_path, safe_program, one="a", two="q")
    project.record_pass()

    done = project.run()

    assert done.returncode == 0, done.stderr
    assert done.stdout == (
        f"fuzz_a: replayed 2 inputs, unchanged since it passed at {_COMMIT}\n"
    )
    assert Store(project.store, project.scratch).corpus("fuzz_a") is None


@pytest.mark.subprocess
def test_a_find_is_saved_named_and_fails_the_check_with_its_log(
    program: Path, tmp_path: Path
) -> None:
    project = Project(tmp_path, program, bad="BUG!")

    done = project.run(FUZZ_TIME="3")

    finds = project.work / "build" / "fuzz-finds" / "fuzz_a"
    saved = [path.name for path in finds.iterdir()]
    assert done.returncode == 1
    assert len(saved) == 1
    assert done.stdout == (
        f"fuzz_a: found a failing input, kept at build/fuzz-finds/fuzz_a/{saved[0]}\n"
    )
    assert "--- fuzz_a ---" in done.stderr
    assert "AddressSanitizer" in done.stderr
