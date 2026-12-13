"""Marking the use of the entries a work folder's key files and stamps name."""

# Covers: shared-store R35
from __future__ import annotations

import os
import time
from pathlib import Path

from tools.store import entries, main

HOUR = 3600
OBJECT = "aa" + "1" * 62
BUILD = "bb" + "2" * 62
PROGRAM = "cc" + "3" * 62
MISSING = "dd" + "4" * 62


def make_entry(store: Path, kind: str, key: str) -> None:
    entries.entry_path(store, kind, key).mkdir(parents=True)
    entries.use(store, key)
    old = time.time() - 5 * HOUR
    os.utime(store / "used" / key, (old, old))


def age(store: Path, key: str) -> float:
    return time.time() - (store / "used" / key).stat().st_mtime


def run_use(store: Path, *args: str) -> int:
    return main(["--store", str(store), "use", *args])


def test_use_marks_each_entry_a_key_file_or_stamp_names(tmp_path: Path) -> None:
    store, work = tmp_path / "store", tmp_path / "work"
    make_entry(store, "objects", OBJECT)
    make_entry(store, "builds", BUILD)
    make_entry(store, "programs", PROGRAM)
    (work / "stamps").mkdir(parents=True)
    (work / "stamps" / "kernel").write_text(f"{BUILD}\n", encoding="utf-8")
    (work / "udev").mkdir()
    (work / "udev" / "a.key").write_text(f"{OBJECT}\n", encoding="utf-8")
    (work / "udev" / "prog.key").write_text(f"{PROGRAM}\n", encoding="utf-8")

    assert run_use(store, str(work)) == 0

    assert all(age(store, key) < HOUR for key in (OBJECT, BUILD, PROGRAM))


def test_use_marks_a_file_given_by_name(tmp_path: Path) -> None:
    store = tmp_path / "store"
    make_entry(store, "builds", BUILD)
    stamp = tmp_path / "stamp"
    stamp.write_text(f"{BUILD}\n", encoding="utf-8")

    assert run_use(store, str(stamp)) == 0

    assert age(store, BUILD) < HOUR


def test_use_leaves_alone_a_key_no_entry_has_and_other_files(tmp_path: Path) -> None:
    store, work = tmp_path / "store", tmp_path / "work"
    (work / "stamps").mkdir(parents=True)
    (work / "stamps" / "gone").write_text(f"{MISSING}\n", encoding="utf-8")
    (work / "notes").write_text(f"{MISSING} and more\n", encoding="utf-8")
    (work / "link").symlink_to(work / "notes")

    assert run_use(store, str(work)) == 0

    assert not (store / "used" / MISSING).exists()


def test_use_skips_the_folders_it_is_told_to(tmp_path: Path) -> None:
    store, work = tmp_path / "store", tmp_path / "work"
    make_entry(store, "objects", OBJECT)
    (work / "tests").mkdir(parents=True)
    (work / "tests" / "a.key").write_text(f"{OBJECT}\n", encoding="utf-8")

    assert run_use(store, "--skip", "tests", str(work)) == 0

    assert age(store, OBJECT) > 4 * HOUR


def test_use_of_a_folder_that_is_missing_is_not_an_error(tmp_path: Path) -> None:
    assert run_use(tmp_path / "store", str(tmp_path / "nowhere")) == 0
