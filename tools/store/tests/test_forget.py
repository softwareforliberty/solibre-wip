"""Forgetting the key files and stamps whose store entry a trim removed."""

# Covers: shared-store R35
from __future__ import annotations

from pathlib import Path

import pytest

from tools.store import entries, main

OBJECT = "aa" + "1" * 62
BUILD = "bb" + "2" * 62
PROGRAM = "cc" + "3" * 62
GONE = "dd" + "4" * 62


def make_store(tmp_path: Path) -> Path:
    store = tmp_path / "store"
    for kind, key in (("objects", OBJECT), ("builds", BUILD), ("programs", PROGRAM)):
        entries.entry_path(store, kind, key).mkdir(parents=True)
    return store


def write_key(path: Path, key: str) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(f"{key}\n", encoding="utf-8")
    return path


def run_forget(store: Path, *args: str) -> int:
    return main(["--store", str(store), "forget", *args])


def test_a_key_file_whose_entry_is_gone_is_removed(tmp_path: Path) -> None:
    store, work = make_store(tmp_path), tmp_path / "work"
    gone = write_key(work / "files" / "core" / "browser.key", GONE)
    kept = [
        write_key(work / "udev" / "a.key", OBJECT),
        write_key(work / "udev" / "prog.key", PROGRAM),
        write_key(work / "stamps" / "toybox.key", BUILD),
    ]

    assert run_forget(store, str(work)) == 0

    assert not gone.exists()
    assert all(path.is_file() for path in kept)


def test_a_stamp_whose_build_is_gone_is_removed(tmp_path: Path) -> None:
    store, work = make_store(tmp_path), tmp_path / "work"
    gone = write_key(work / "stamps" / "kernel", GONE)
    kept = write_key(work / "stamps" / "bash", BUILD)

    assert run_forget(store, str(work)) == 0

    assert not gone.exists()
    assert kept.is_file()


def test_a_lone_key_without_the_suffix_outside_stamps_stays(tmp_path: Path) -> None:
    # A library's digest file holds a bare hash that no entry has; removing
    # it would relink everything that depends on the library.
    store, work = make_store(tmp_path), tmp_path / "work"
    digest = write_key(work / "digests" / "freetype", GONE)
    other = work / "notes.key"
    other.write_text("not a key\n", encoding="utf-8")

    assert run_forget(store, str(work)) == 0

    assert digest.is_file()
    assert other.is_file()


def test_nothing_is_removed_when_the_store_has_no_objects(tmp_path: Path) -> None:
    # A step without the store mounted would see every entry as gone; the
    # status tells the caller the folder was not swept.
    work = tmp_path / "work"
    key = write_key(work / "udev" / "a.key", OBJECT)

    assert run_forget(tmp_path / "no-store", str(work)) == 3

    assert key.is_file()


def test_the_skipped_folders_are_not_entered(tmp_path: Path) -> None:
    store, work = make_store(tmp_path), tmp_path / "work"
    gone = write_key(work / "tests" / "gate" / "prog.key", GONE)

    assert run_forget(store, "--skip", "tests", str(work)) == 0

    assert gone.is_file()


def test_a_missing_folder_is_not_an_error(tmp_path: Path) -> None:
    assert run_forget(make_store(tmp_path), str(tmp_path / "nowhere")) == 0


def test_forget_needs_a_folder(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert run_forget(make_store(tmp_path)) == 2
    assert "usage: forget" in capsys.readouterr().err
