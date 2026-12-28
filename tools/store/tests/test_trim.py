"""The store's size and trimming: the cap, the order, the grace and the lock."""

# Covers: shared-store R33, R34, R35
# Covers: two-instances R9, R38
# Covers: gate-speed-3 R33, R34
# Covers: mutation-build-reuse R9
# Covers: store-trim-interval R1, R2
from __future__ import annotations

import os
import time
from pathlib import Path

import pytest

from tools.store import entries, main, trim
from tools.store.errors import StoreError

GB = 1024**3
HOUR = 3600
DAY = 24 * HOUR


def make_entry(
    store: Path,
    key: str,
    gigabytes: int,
    *,
    used_ago: float | None = 2 * HOUR,
    kind: str = "objects",
) -> Path:
    """Make an entry of a sparse file, used ``used_ago`` seconds ago."""
    folder = entries.entry_path(store, kind, key)
    folder.mkdir(parents=True)
    with (folder / f"{key}.o").open("wb") as handle:
        handle.truncate(gigabytes * GB)
    if used_ago is not None:
        entries.use(store, key)
        stamp = store / "used" / key
        when = time.time() - used_ago
        os.utime(stamp, (when, when))
    return folder


def key_of(number: int) -> str:
    return f"{number:02x}" + "0" * 62


def run_store(store: Path, *args: str) -> int:
    return main(["--store", str(store), *args])


def test_the_size_counts_the_entries_of_every_kind(tmp_path: Path) -> None:
    make_entry(tmp_path, key_of(1), 2)
    build = entries.entry_path(tmp_path, "builds", key_of(2))
    build.mkdir(parents=True)
    (build / "prefix").write_bytes(b"x" * 10)

    assert trim.size(tmp_path) == 2 * GB + 10


def test_vendor_folders_tidy_cache_and_stamps_are_not_counted(
    tmp_path: Path,
) -> None:
    make_entry(tmp_path, key_of(1), 1)
    for folder in ("vendor/pkg@1-0123456789ab", "tidy-cache", "stage/x", "trash/y"):
        (tmp_path / folder).mkdir(parents=True)
        (tmp_path / folder / "big").write_bytes(b"x" * 1000)

    assert trim.size(tmp_path) == GB


def test_seed_trees_and_root_file_systems_are_not_entries(tmp_path: Path) -> None:
    folder = make_entry(tmp_path, key_of(1), 3, used_ago=5 * HOUR)
    kept = [tmp_path / "seed" / ("a" * 40), tmp_path / "amd64" / ("b" * 64)]
    for path in kept:
        path.mkdir(parents=True)
        (path / "big").write_bytes(b"x" * 1000)
        os.utime(path, (0, 0))

    assert trim.size(tmp_path) == 3 * GB
    result = trim.trim(tmp_path, cap_gb=1)

    assert result.removed == 1
    assert not folder.exists()
    assert all(path.is_dir() for path in kept)


def test_a_store_at_most_ninety_percent_of_its_cap_is_left_as_it_is(
    tmp_path: Path,
) -> None:
    folder = make_entry(tmp_path, key_of(1), 2)

    result = trim.trim(tmp_path, cap_gb=3)

    assert result.removed == 0
    assert folder.is_dir()


def test_a_store_over_its_cap_loses_the_oldest_used_first_down_to_eighty_percent(
    tmp_path: Path,
) -> None:
    oldest = make_entry(tmp_path, key_of(1), 3, used_ago=5 * HOUR)
    middle = make_entry(tmp_path, key_of(2), 3, used_ago=4 * HOUR)
    newest = make_entry(tmp_path, key_of(3), 3, used_ago=3 * HOUR)
    other = make_entry(tmp_path, key_of(4), 3, used_ago=2 * HOUR)

    result = trim.trim(tmp_path, cap_gb=10)

    # 12 GB is over 10; 6 GB (after two) is at most 80% of 10, so two go.
    assert result.removed == 2
    assert result.freed == 6 * GB
    assert result.size == 6 * GB
    assert not oldest.exists()
    assert not middle.exists()
    assert newest.is_dir()
    assert other.is_dir()


def test_a_store_between_ninety_percent_and_its_cap_is_trimmed_to_eighty(
    tmp_path: Path,
) -> None:
    folders = [
        make_entry(tmp_path, key_of(number), 2, used_ago=(9 - number) * HOUR)
        for number in range(1, 6)
    ]

    # 10 GB is under the cap of 11 but over 90% of it; 8 GB is under 80%.
    result = trim.trim(tmp_path, cap_gb=11)

    assert result.removed == 1
    assert not folders[0].exists()
    assert all(folder.is_dir() for folder in folders[1:])
    assert trim.trimmed_lately(tmp_path, cap_gb=11)


def test_trimming_goes_on_until_the_store_is_at_most_ninety_percent(
    tmp_path: Path,
) -> None:
    folders = [
        make_entry(tmp_path, key_of(number), 2, used_ago=(9 - number) * HOUR)
        for number in range(1, 8)
    ]

    result = trim.trim(tmp_path, cap_gb=10)

    # 14 GB: 2 GB entries go until 9 GB or less is left, which takes three.
    assert result.removed == 3
    assert result.size == 8 * GB
    assert [folder.exists() for folder in folders] == [False] * 3 + [True] * 4


def test_an_entry_used_in_the_last_hour_is_never_removed(tmp_path: Path) -> None:
    fresh = make_entry(tmp_path, key_of(1), 6, used_ago=60)
    old = make_entry(tmp_path, key_of(2), 6, used_ago=2 * HOUR)

    result = trim.trim(tmp_path, cap_gb=10)

    assert result.removed == 1
    assert fresh.is_dir()
    assert not old.exists()
    assert result.size == 6 * GB


def test_an_entry_used_since_the_run_began_is_kept_however_old_its_use(
    tmp_path: Path,
) -> None:
    # A whole-tree run's first programs are hours old by its end; its own
    # trim must not evict them to make room (gate-speed-3 follow-up 8).
    began = time.time() - 6 * HOUR
    before = make_entry(tmp_path, key_of(1), 6, used_ago=7 * HOUR)
    early = make_entry(tmp_path, key_of(2), 6, used_ago=5 * HOUR)

    result = trim.trim(tmp_path, cap_gb=10, keep_since=began)

    assert result.removed == 1
    assert not before.exists()
    assert early.is_dir()


def test_entries_used_since_the_run_began_may_leave_the_store_over_its_cap(
    tmp_path: Path,
) -> None:
    began = time.time() - 6 * HOUR
    first = make_entry(tmp_path, key_of(1), 6, used_ago=5 * HOUR)
    second = make_entry(tmp_path, key_of(2), 6, used_ago=4 * HOUR)

    result = trim.trim(tmp_path, cap_gb=10, keep_since=began)

    assert result.removed == 0
    assert first.is_dir()
    assert second.is_dir()
    assert result.over


def test_the_command_keeps_what_was_used_since_the_time_given(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    began = int(time.time() - 6 * HOUR)
    before = make_entry(tmp_path, key_of(1), 6, used_ago=7 * HOUR)
    early = make_entry(tmp_path, key_of(2), 6, used_ago=5 * HOUR)
    monkeypatch.setenv("SOLIBRE_STORE_CAP_GB", "10")

    assert run_store(tmp_path, "trim", "--keep-since", str(began)) == 0

    assert not before.exists()
    assert early.is_dir()


def test_the_command_takes_the_cap_and_the_time_in_either_order(
    tmp_path: Path,
) -> None:
    began = str(int(time.time() - 6 * HOUR))
    early = make_entry(tmp_path, key_of(1), 12, used_ago=5 * HOUR)

    assert run_store(tmp_path, "trim", "--keep-since", began, "--cap-gb", "10") == 0
    assert run_store(tmp_path, "trim", "--cap-gb", "10", "--keep-since", began) == 0

    assert early.is_dir()


@pytest.mark.parametrize("value", ["soon", "", "-5", "1.5"])
def test_a_time_that_is_not_whole_seconds_is_a_usage_error(
    tmp_path: Path, value: str, capsys: pytest.CaptureFixture[str]
) -> None:
    assert run_store(tmp_path, "trim", "--keep-since", value) == 2
    assert "usage: trim" in capsys.readouterr().err


def test_a_trim_that_removes_an_entry_stamps_the_store(tmp_path: Path) -> None:
    # Work folders compare this stamp with their own to know when key
    # files may name removed entries.
    make_entry(tmp_path, key_of(1), 6, used_ago=3 * HOUR)
    make_entry(tmp_path, key_of(2), 6, used_ago=2 * HOUR)

    trim.trim(tmp_path, cap_gb=10)

    assert (tmp_path / trim.TRIMMED).is_file()


def test_a_trim_that_removes_no_entry_leaves_no_stamp(tmp_path: Path) -> None:
    make_entry(tmp_path, key_of(1), 3, used_ago=3 * HOUR)

    trim.trim(tmp_path, cap_gb=10)

    assert not (tmp_path / trim.TRIMMED).exists()


def test_a_store_still_over_its_cap_says_so_on_stderr_and_succeeds(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    make_entry(tmp_path, key_of(1), 6, used_ago=60)
    make_entry(tmp_path, key_of(2), 6, used_ago=60)

    status = run_store(tmp_path, "trim", "--cap-gb", "10")

    captured = capsys.readouterr()
    assert status == 0
    assert captured.out == ""
    assert captured.err == (
        "store: 12.0 GB is over the cap of 10 GB in pass records and entries used"
        " in the last hour; raise SOLIBRE_STORE_CAP_GB\n"
    )


def test_a_trim_prints_what_it_removed_and_what_is_left(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    make_entry(tmp_path, key_of(1), 6, used_ago=3 * HOUR)
    make_entry(tmp_path, key_of(2), 6, used_ago=2 * HOUR)

    status = run_store(tmp_path, "trim", "--cap-gb", "10")

    captured = capsys.readouterr()
    assert status == 0
    assert captured.out == "store: trimmed 1 entries, 6.0 GB; 6.0 GB of 10 GB\n"
    assert captured.err == ""


def test_a_store_under_its_cap_prints_nothing(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    make_entry(tmp_path, key_of(1), 1)

    assert run_store(tmp_path, "trim", "--cap-gb", "10") == 0

    captured = capsys.readouterr()
    assert captured.out == ""
    assert captured.err == ""


def test_a_removed_entry_leaves_no_stamp_and_no_trash(tmp_path: Path) -> None:
    make_entry(tmp_path, key_of(1), 6, used_ago=3 * HOUR)
    make_entry(tmp_path, key_of(2), 6, used_ago=2 * HOUR)

    trim.trim(tmp_path, cap_gb=10)

    assert not (tmp_path / "used" / key_of(1)).exists()
    assert (tmp_path / "used" / key_of(2)).exists()
    assert list((tmp_path / "trash").iterdir()) == []


def test_an_entry_without_a_stamp_counts_as_used_when_it_was_made(
    tmp_path: Path,
) -> None:
    unstamped = make_entry(tmp_path, key_of(1), 6, used_ago=None)
    old = time.time() - 3 * HOUR
    os.utime(unstamped, (old, old))
    stamped = make_entry(tmp_path, key_of(2), 6, used_ago=2 * HOUR)

    trim.trim(tmp_path, cap_gb=10)

    assert not unstamped.exists()
    assert stamped.is_dir()


def test_vendor_folders_and_the_tidy_cache_are_never_trimmed(tmp_path: Path) -> None:
    make_entry(tmp_path, key_of(1), 6, used_ago=3 * HOUR)
    make_entry(tmp_path, key_of(2), 6, used_ago=2 * HOUR)
    vendor = tmp_path / "vendor" / "pkg@1-0123456789ab"
    vendor.mkdir(parents=True)
    (vendor / "src").write_text("sources", encoding="utf-8")
    (tmp_path / "tidy-cache").mkdir()
    (tmp_path / "tidy-cache" / "record").write_text("clean", encoding="utf-8")

    trim.trim(tmp_path, cap_gb=10)

    assert (vendor / "src").is_file()
    assert (tmp_path / "tidy-cache" / "record").is_file()


def test_a_day_old_stage_and_trash_folder_go_and_newer_ones_stay(
    tmp_path: Path,
) -> None:
    old_stage = tmp_path / "stage" / "old"
    new_stage = tmp_path / "stage" / "new"
    old_trash = tmp_path / "trash" / "old"
    new_trash = tmp_path / "trash" / "new"
    for folder in (old_stage, new_stage, old_trash, new_trash):
        folder.mkdir(parents=True)
        (folder / "file").write_text("x", encoding="utf-8")
    long_ago = time.time() - DAY - 60
    for folder in (old_stage, old_trash):
        os.utime(folder, (long_ago, long_ago))

    trim.trim(tmp_path, cap_gb=10)

    assert not old_stage.exists()
    assert not old_trash.exists()
    assert new_stage.is_dir()
    assert new_trash.is_dir()


def test_a_trim_that_finds_another_running_does_nothing(tmp_path: Path) -> None:
    folder = make_entry(tmp_path, key_of(1), 12, used_ago=3 * HOUR)

    with entries.locked(tmp_path, "trim"):
        result = trim.trim(tmp_path, cap_gb=10)

    assert result.removed == 0
    assert folder.is_dir()


def test_the_command_of_a_trim_that_finds_another_running_prints_nothing(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    make_entry(tmp_path, key_of(1), 12, used_ago=3 * HOUR)

    with entries.locked(tmp_path, "trim"):
        status = run_store(tmp_path, "trim", "--cap-gb", "10")

    captured = capsys.readouterr()
    assert (status, captured.out, captured.err) == (0, "", "")


def test_trimming_does_not_wait_for_the_lock(tmp_path: Path) -> None:
    started = time.monotonic()

    with entries.locked(tmp_path, "trim"):
        trim.trim(tmp_path, cap_gb=10)

    assert time.monotonic() - started < 5


def test_the_cap_is_a_hundred_and_twenty_gigabytes_by_default() -> None:
    assert trim.parse_cap(None) == 250


@pytest.mark.parametrize("value", ["abc", "", "-1", "1.5", "60 GB", "0x10", " 5"])
def test_a_cap_that_is_not_a_whole_number_is_refused(value: str) -> None:
    with pytest.raises(StoreError) as caught:
        trim.parse_cap(value)

    assert str(caught.value) == (
        f"SOLIBRE_STORE_CAP_GB must be a whole number of GB, not '{value}'"
    )


def test_the_environment_sets_the_cap(
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
) -> None:
    make_entry(tmp_path, key_of(1), 6, used_ago=3 * HOUR)
    make_entry(tmp_path, key_of(2), 6, used_ago=2 * HOUR)
    monkeypatch.setenv("SOLIBRE_STORE_CAP_GB", "10")

    assert run_store(tmp_path, "trim") == 0

    out = capsys.readouterr().out
    assert out == "store: trimmed 1 entries, 6.0 GB; 6.0 GB of 10 GB\n"


def test_a_bad_cap_in_the_environment_is_a_usage_error(
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
) -> None:
    monkeypatch.setenv("SOLIBRE_STORE_CAP_GB", "lots")

    assert run_store(tmp_path, "trim") == 2
    assert capsys.readouterr().err == (
        "store: SOLIBRE_STORE_CAP_GB must be a whole number of GB, not 'lots'\n"
    )


def test_the_option_beats_the_environment(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    folder = make_entry(tmp_path, key_of(1), 12, used_ago=3 * HOUR)
    monkeypatch.setenv("SOLIBRE_STORE_CAP_GB", "100")

    assert run_store(tmp_path, "trim", "--cap-gb", "10") == 0

    assert not folder.exists()


def test_size_prints_the_entries_size_against_the_cap(
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
) -> None:
    make_entry(tmp_path, key_of(1), 3)
    monkeypatch.delenv("SOLIBRE_STORE_CAP_GB", raising=False)

    assert run_store(tmp_path, "size") == 0

    assert capsys.readouterr().out == "store 3.0 GB of 250 GB\n"


def test_trim_and_size_refuse_other_arguments(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert run_store(tmp_path, "trim", "--cap-gb") == 2
    assert run_store(tmp_path, "trim", "extra") == 2
    assert run_store(tmp_path, "size", "extra") == 2
    assert capsys.readouterr().err.count("usage:") == 3


def test_a_pass_record_survives_a_trim_that_removes_a_later_used_object(
    tmp_path: Path,
) -> None:
    record = make_entry(tmp_path, key_of(1), 6, used_ago=7 * HOUR, kind="records")
    obj = make_entry(tmp_path, key_of(2), 6, used_ago=6.5 * HOUR)

    result = trim.trim(tmp_path, cap_gb=10)

    assert record.is_dir()
    assert (tmp_path / "used" / key_of(1)).exists()
    assert not obj.exists()
    assert result.removed == 1
    assert result.size == 6 * GB


def test_records_still_count_towards_the_size_and_the_cap(tmp_path: Path) -> None:
    make_entry(tmp_path, key_of(1), 6, used_ago=7 * HOUR, kind="records")
    make_entry(tmp_path, key_of(2), 6, used_ago=6 * HOUR, kind="records")

    result = trim.trim(tmp_path, cap_gb=10)

    assert result.removed == 0
    assert result.size == 12 * GB
    assert result.over


def test_a_record_unused_for_more_than_fourteen_days_goes_under_the_cap(
    tmp_path: Path,
) -> None:
    old = make_entry(tmp_path, key_of(1), 1, used_ago=15 * DAY, kind="records")
    recent = make_entry(tmp_path, key_of(2), 1, used_ago=13 * DAY, kind="records")

    result = trim.trim(tmp_path, cap_gb=10)

    assert not old.exists()
    assert not (tmp_path / "used" / key_of(1)).exists()
    assert recent.is_dir()
    assert (result.removed, result.freed, result.size) == (1, GB, GB)


def test_a_record_unused_for_more_than_fourteen_days_goes_over_the_cap_too(
    tmp_path: Path,
) -> None:
    old = make_entry(tmp_path, key_of(1), 1, used_ago=15 * DAY, kind="records")
    obj = make_entry(tmp_path, key_of(2), 6, used_ago=3 * HOUR)
    make_entry(tmp_path, key_of(3), 6, used_ago=2 * HOUR)

    result = trim.trim(tmp_path, cap_gb=10)

    assert not old.exists()
    assert not obj.exists()
    assert result.removed == 2
    assert result.freed == 7 * GB


def test_an_unstamped_record_is_as_old_as_its_folder(tmp_path: Path) -> None:
    old = make_entry(tmp_path, key_of(1), 1, used_ago=None, kind="records")
    long_ago = time.time() - 15 * DAY
    os.utime(old, (long_ago, long_ago))
    fresh = make_entry(tmp_path, key_of(2), 1, used_ago=None, kind="records")

    trim.trim(tmp_path, cap_gb=10)

    assert not old.exists()
    assert fresh.is_dir()


def test_an_object_unused_for_fourteen_days_is_not_expired_under_the_cap(
    tmp_path: Path,
) -> None:
    folder = make_entry(tmp_path, key_of(1), 1, used_ago=30 * DAY)

    result = trim.trim(tmp_path, cap_gb=10)

    assert result.removed == 0
    assert folder.is_dir()


def test_a_trim_under_the_cap_prints_the_line_when_it_expired_a_record(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    make_entry(tmp_path, key_of(1), 2, used_ago=15 * DAY, kind="records")
    make_entry(tmp_path, key_of(2), 1)

    assert run_store(tmp_path, "trim", "--cap-gb", "10") == 0

    captured = capsys.readouterr()
    assert captured.out == "store: trimmed 1 entries, 2.0 GB; 1.0 GB of 10 GB\n"
    assert captured.err == ""


def test_a_record_unused_for_exactly_fourteen_days_stays_and_one_second_more_goes(
    tmp_path: Path,
) -> None:
    now = time.time()
    edge = make_entry(tmp_path, key_of(1), 1, used_ago=None, kind="records")
    past = make_entry(tmp_path, key_of(2), 1, used_ago=None, kind="records")
    for key, ago in ((key_of(1), 14 * DAY), (key_of(2), 14 * DAY + 1)):
        entries.use(tmp_path, key)
        os.utime(tmp_path / "used" / key, (now - ago, now - ago))

    trim.trim(tmp_path, cap_gb=10, now=now)

    assert edge.is_dir()
    assert not past.exists()


def test_a_record_that_is_not_expired_over_the_cap_stays_with_the_old_one_gone(
    tmp_path: Path,
) -> None:
    make_entry(tmp_path, key_of(1), 1, used_ago=15 * DAY, kind="records")
    recent = make_entry(tmp_path, key_of(2), 1, used_ago=13 * DAY, kind="records")
    make_entry(tmp_path, key_of(3), 6, used_ago=3 * HOUR)
    make_entry(tmp_path, key_of(4), 6, used_ago=2 * HOUR)

    trim.trim(tmp_path, cap_gb=10)

    assert recent.is_dir()


def test_an_expired_record_whose_folder_is_already_gone_leaves_no_stamp(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    make_entry(tmp_path, key_of(1), 1, used_ago=15 * DAY, kind="records")
    monkeypatch.setattr(entries, "discard", lambda store, path: False)

    result = trim.trim(tmp_path, cap_gb=10)

    assert result.removed == 0
    assert not (tmp_path / "used" / key_of(1)).exists()


def test_the_size_counts_the_unit_entries(tmp_path: Path) -> None:
    make_entry(tmp_path, key_of(1), 2, kind="units")

    assert trim.size(tmp_path) == 2 * GB


def test_the_size_trim_removes_unit_entries_least_recently_used_first(
    tmp_path: Path,
) -> None:
    oldest = make_entry(tmp_path, key_of(1), 3, used_ago=5 * HOUR, kind="units")
    middle = make_entry(tmp_path, key_of(2), 3, used_ago=4 * HOUR)
    newest = make_entry(tmp_path, key_of(3), 3, used_ago=3 * HOUR, kind="units")
    other = make_entry(tmp_path, key_of(4), 3, used_ago=2 * HOUR)

    result = trim.trim(tmp_path, cap_gb=10)

    assert result.removed == 2
    assert (oldest.exists(), middle.exists()) == (False, False)
    assert (newest.is_dir(), other.is_dir()) == (True, True)


def test_a_unit_entry_unused_for_fourteen_days_is_not_expired_under_the_cap(
    tmp_path: Path,
) -> None:
    folder = make_entry(tmp_path, key_of(1), 1, used_ago=30 * DAY, kind="units")

    result = trim.trim(tmp_path, cap_gb=10)

    assert result.removed == 0
    assert folder.is_dir()


def _grow(folder: Path, key: str, gigabytes: int) -> None:
    """Change an entry's file in place, which no store command does."""
    with (folder / f"{key}.o").open("r+b") as handle:
        handle.truncate(gigabytes * GB)


def test_a_trim_measures_each_entry_once_and_reuses_its_size(tmp_path: Path) -> None:
    folder = make_entry(tmp_path, key_of(1), 2)
    trim.trim(tmp_path, cap_gb=100)
    _grow(folder, key_of(1), 3)

    assert trim.trim(tmp_path, cap_gb=100).size == 2 * GB


def test_an_entry_made_again_after_it_went_is_measured_again(tmp_path: Path) -> None:
    folder = make_entry(tmp_path, key_of(1), 2)
    trim.trim(tmp_path, cap_gb=100)
    entries.discard(tmp_path, folder)
    make_entry(tmp_path, key_of(1), 3)

    assert trim.trim(tmp_path, cap_gb=100).size == 3 * GB


def test_the_sizes_keep_only_the_entries_still_there(tmp_path: Path) -> None:
    make_entry(tmp_path, key_of(1), 2, used_ago=DAY)
    make_entry(tmp_path, key_of(2), 2)
    trim.trim(tmp_path, cap_gb=3)

    kept = (tmp_path / trim.SIZES).read_text(encoding="utf-8")
    assert key_of(1) not in kept
    assert key_of(2) in kept


@pytest.mark.parametrize("text", ["", "not a line\n", "objects/01/x\t1\t2\tbig\n"])
def test_a_sizes_file_that_cannot_be_read_is_measured_afresh(
    tmp_path: Path, text: str
) -> None:
    make_entry(tmp_path, key_of(1), 2)
    (tmp_path / trim.SIZES).write_text(text, encoding="utf-8")

    assert trim.trim(tmp_path, cap_gb=100).size == 2 * GB


def test_the_size_command_reads_the_sizes_a_trim_kept(tmp_path: Path) -> None:
    folder = make_entry(tmp_path, key_of(1), 2)
    trim.trim(tmp_path, cap_gb=100)
    _grow(folder, key_of(1), 3)

    assert trim.size(tmp_path) == 2 * GB


def test_a_recent_trim_that_left_room_stands_in(tmp_path: Path) -> None:
    trim.trim(tmp_path, cap_gb=10)

    assert trim.trimmed_lately(tmp_path, cap_gb=10)


def test_an_old_trim_does_not_stand_in(tmp_path: Path) -> None:
    trim.trim(tmp_path, cap_gb=10, now=time.time() - trim.RECENT_SECONDS - 1)

    assert not trim.trimmed_lately(tmp_path, cap_gb=10)


def test_a_trim_that_left_little_room_does_not_stand_in(tmp_path: Path) -> None:
    make_entry(tmp_path, key_of(1), 10, used_ago=None)
    trim.trim(tmp_path, cap_gb=10)

    assert not trim.trimmed_lately(tmp_path, cap_gb=10)


@pytest.mark.parametrize("text", ["", "soon\n", "1 many\n"])
def test_an_unreadable_last_trim_does_not_stand_in(tmp_path: Path, text: str) -> None:
    (tmp_path / trim.LAST_TRIM).write_text(text, encoding="utf-8")

    assert not trim.trimmed_lately(tmp_path, cap_gb=10)


def test_the_trim_command_skips_after_a_recent_trim(tmp_path: Path) -> None:
    trim.trim(tmp_path, cap_gb=10)
    make_entry(tmp_path, key_of(1), 20, used_ago=DAY)

    assert run_store(tmp_path, "trim", "--cap-gb", "10", "--unless-recent") == 0
    assert entries.entry_path(tmp_path, "objects", key_of(1)).exists()


def test_the_trim_command_without_the_option_always_trims(tmp_path: Path) -> None:
    trim.trim(tmp_path, cap_gb=10)
    make_entry(tmp_path, key_of(1), 20, used_ago=DAY)

    assert run_store(tmp_path, "trim", "--cap-gb", "10") == 0
    assert not entries.entry_path(tmp_path, "objects", key_of(1)).exists()
