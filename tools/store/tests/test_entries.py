"""The store's entries: their layout, their stages and their publishing."""

# Covers: shared-store R20, R35
from __future__ import annotations

import os
import signal
import subprocess
import sys
import time
from pathlib import Path

import pytest

from tools.store import entries

ROOT = Path(__file__).resolve().parents[3]
KEY = "ab" + "c" * 62
OTHER = "cd" + "e" * 62


def make_stage(store: Path, content: str) -> Path:
    """Make a stage folder holding one file."""
    stage = store / "stage" / "x"
    stage.mkdir(parents=True)
    (stage / "file").write_text(content, encoding="utf-8")
    return stage


def test_an_entry_lives_under_its_kind_and_the_start_of_its_key(tmp_path: Path) -> None:
    path = entries.entry_path(tmp_path, "objects", KEY)

    assert path == tmp_path / "objects" / "ab" / KEY


def test_find_returns_nothing_for_a_key_the_store_lacks(tmp_path: Path) -> None:
    assert entries.find(tmp_path, "objects", KEY) is None


def test_publish_puts_a_stage_in_place_whole(tmp_path: Path) -> None:
    stage = make_stage(tmp_path, "one")

    assert entries.publish(tmp_path, "objects", KEY, stage) is True

    found = entries.find(tmp_path, "objects", KEY)
    assert found is not None
    assert (found / "file").read_text(encoding="utf-8") == "one"
    assert not stage.exists()


def test_a_second_publish_of_a_key_loses_and_leaves_the_first_entry(
    tmp_path: Path,
) -> None:
    entries.publish(tmp_path, "objects", KEY, make_stage(tmp_path, "one"))

    assert (
        entries.publish(tmp_path, "objects", KEY, make_stage(tmp_path, "two")) is False
    )

    found = entries.find(tmp_path, "objects", KEY)
    assert found is not None
    assert (found / "file").read_text(encoding="utf-8") == "one"


def test_entries_of_two_kinds_with_one_key_are_two_entries(tmp_path: Path) -> None:
    entries.publish(tmp_path, "objects", KEY, make_stage(tmp_path, "one"))

    assert entries.find(tmp_path, "programs", KEY) is None


def test_a_stage_is_removed_when_its_block_ends(tmp_path: Path) -> None:
    with entries.staged(tmp_path, "unit") as stage:
        (stage / "partial").write_text("x", encoding="utf-8")
        assert stage.parent == tmp_path / "stage"

    assert not stage.exists()


def test_a_stage_is_open_to_every_user_so_a_program_in_it_runs_as_any(
    tmp_path: Path,
) -> None:
    with entries.staged(tmp_path, "unit") as stage:
        assert stage.stat().st_mode & 0o777 == 0o755


def test_a_stage_is_removed_when_its_block_raises(tmp_path: Path) -> None:
    with pytest.raises(RuntimeError), entries.staged(tmp_path, "unit") as stage:
        (stage / "partial").write_text("x", encoding="utf-8")
        raise RuntimeError

    assert not stage.exists()


def test_two_stages_of_one_name_are_two_folders(tmp_path: Path) -> None:
    with (
        entries.staged(tmp_path, "unit") as first,
        entries.staged(tmp_path, "unit") as second,
    ):
        assert first != second


def test_a_published_stage_leaves_nothing_behind(tmp_path: Path) -> None:
    with entries.staged(tmp_path, "unit") as stage:
        (stage / "file").write_text("one", encoding="utf-8")
        entries.publish(tmp_path, "objects", KEY, stage)

    assert list((tmp_path / "stage").iterdir()) == []


def test_a_stage_that_lost_its_race_is_removed(tmp_path: Path) -> None:
    entries.publish(tmp_path, "objects", KEY, make_stage(tmp_path, "one"))

    with entries.staged(tmp_path, "unit") as stage:
        (stage / "file").write_text("two", encoding="utf-8")
        entries.publish(tmp_path, "objects", KEY, stage)

    assert list((tmp_path / "stage").iterdir()) == []


@pytest.mark.subprocess
def test_a_stage_is_removed_when_its_process_is_terminated(tmp_path: Path) -> None:
    code = (
        "import sys, time\n"
        "from pathlib import Path\n"
        "from tools.store import entries\n"
        "with entries.staged(Path(sys.argv[1]), 'unit') as stage:\n"
        "    print(stage, flush=True)\n"
        "    time.sleep(30)\n"
    )
    child = subprocess.Popen(  # noqa: S603 - fixed arguments
        [sys.executable, "-c", code, str(tmp_path)],
        cwd=ROOT,
        stdout=subprocess.PIPE,
        text=True,
    )
    assert child.stdout is not None
    stage = Path(child.stdout.readline().strip())
    assert stage.is_dir()

    child.send_signal(signal.SIGTERM)
    child.wait(timeout=10)

    assert not stage.exists()
    assert child.returncode != 0


def test_using_an_entry_stamps_it_without_changing_the_entry(tmp_path: Path) -> None:
    entries.publish(tmp_path, "objects", KEY, make_stage(tmp_path, "one"))
    entry = entries.entry_path(tmp_path, "objects", KEY)
    old = time.time() - 1000
    os.utime(entry, (old, old))
    os.utime(entry / "file", (old, old))

    entries.use(tmp_path, KEY)

    assert (tmp_path / "used" / KEY).stat().st_mtime > old + 500
    assert entry.stat().st_mtime == pytest.approx(old)
    assert (entry / "file").stat().st_mtime == pytest.approx(old)


def test_using_an_entry_again_moves_its_stamp_forward(tmp_path: Path) -> None:
    entries.use(tmp_path, KEY)
    stamp = tmp_path / "used" / KEY
    old = time.time() - 1000
    os.utime(stamp, (old, old))

    entries.use(tmp_path, KEY)

    assert stamp.stat().st_mtime > old + 500


def test_using_two_entries_makes_two_stamps(tmp_path: Path) -> None:
    entries.use(tmp_path, KEY)
    entries.use(tmp_path, OTHER)

    assert sorted(p.name for p in (tmp_path / "used").iterdir()) == [KEY, OTHER]
