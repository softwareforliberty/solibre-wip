"""The store's size and trimming: the cap, the order and the grace."""

from __future__ import annotations

import os
import shutil
import time
from collections.abc import Iterator
from dataclasses import dataclass
from pathlib import Path

from tools.store import entries
from tools.store.errors import StoreError

CAP_VARIABLE = "SOLIBRE_STORE_CAP_GB"
DEFAULT_CAP_GB = 250
BYTES_PER_GB = 1024**3
RECORDS = "records"
UNITS = "units"
KINDS = ("objects", "programs", "builds", UNITS, RECORDS)
GRACE_SECONDS = 3600
STALE_SECONDS = 24 * 3600
RECORD_EXPIRY_SECONDS = 14 * 24 * 3600
# A full trim that finds the entries over TRIGGER_PERCENT of the cap removes
# the oldest used down to TARGET_PERCENT (store-trim-interval R3): the store
# sat between 90% and the cap, where a run's trim never stood in for the
# next (R1), so every gate scanned it, 5 to 9 s (2026-12-28).
TRIGGER_PERCENT = 90
TARGET_PERCENT = 80
TRIM_LOCK = "trim"
# Touched by a trim that removes an entry, so a work folder can tell its key
# files may name removed entries (marks.forget_gone).
TRIMMED = "trimmed"
# The sizes a trim measured, so the next measures only new entries: a line
# per entry of its path in the store, its folder's inode and change time,
# and its size, tab separated. An entry never changes once published, and a
# folder made again under the same key is a new folder with a new change
# time, so a line whose folder stats still match holds the entry's size.
SIZES = "sizes"
# When the last full trim ended and the entries' size it left, as two
# numbers on a line: a run's trim (trim --unless-recent) skips the scan while
# that trim is younger than RECENT_SECONDS and left more than a tenth of the
# cap free (store-trim-interval R1).
LAST_TRIM = "last-trim"
RECENT_SECONDS = 3600
RECENT_ROOM_PERCENT = 100 - TRIGGER_PERCENT


@dataclass(frozen=True)
class Entry:
    """One entry of the store, with what trimming needs to know of it."""

    path: Path
    key: str
    kind: str
    size: int
    last_use: float


@dataclass(frozen=True)
class Trimmed:
    """What one trim did: entries removed, bytes freed, bytes left."""

    removed: int
    freed: int
    size: int
    cap_gb: int
    skipped: bool = False

    @property
    def over(self) -> bool:
        """Whether the entries still exceed the cap; never for a skipped trim."""
        return not self.skipped and self.size > self.cap_gb * BYTES_PER_GB


def parse_cap(value: str | None) -> int:
    """Return the cap in whole GB from a setting's text.

    Args:
        value: The text of ``SOLIBRE_STORE_CAP_GB``, or ``None`` for the
            default.

    Returns:
        The cap in GB.

    Raises:
        StoreError: If the text is not a whole number of GB.
    """
    if value is None:
        return DEFAULT_CAP_GB
    if not (value.isascii() and value.isdigit()):
        raise StoreError(f"{CAP_VARIABLE} must be a whole number of GB, not '{value}'")
    return int(value)


def format_gb(size: int) -> str:
    """Return a size in bytes as GB with one decimal."""
    return f"{size / BYTES_PER_GB:.1f}"


def _folder_size(path: Path) -> int:
    total = 0
    for folder, _names, files in os.walk(path):
        for name in files:
            try:
                total += os.lstat(Path(folder, name)).st_size
            except FileNotFoundError:
                continue
    return total


def _entry_folders(store: Path, kinds: tuple[str, ...] = KINDS) -> Iterator[Path]:
    for kind in kinds:
        for prefix in sorted((store / kind).glob("??")):
            yield from sorted(path for path in prefix.iterdir() if path.is_dir())


def _last_use(store: Path, folder: Path) -> float:
    try:
        return (store / entries.USED / folder.name).stat().st_mtime
    except FileNotFoundError:
        return folder.stat().st_mtime


# What a sizes line holds beside the path: the folder's inode and change
# time, and the entry's size.
_Measure = tuple[int, int, int]


def _read_sizes(store: Path) -> dict[str, _Measure]:
    """Return the sizes the last trim kept, by path; none that cannot be read."""
    sizes: dict[str, _Measure] = {}
    try:
        text = (store / SIZES).read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError):
        return sizes
    for line in text.splitlines():
        fields = line.split("\t")
        if len(fields) != 4:
            continue
        try:
            sizes[fields[0]] = (int(fields[1]), int(fields[2]), int(fields[3]))
        except ValueError:
            continue
    return sizes


def _write_sizes(store: Path, found: list[Entry], marks: dict[Path, _Measure]) -> None:
    """Keep the sizes of the entries still there, for the next trim."""
    lines = [
        f"{entry.path.relative_to(store)}\t{marks[entry.path][0]}"
        f"\t{marks[entry.path][1]}\t{entry.size}\n"
        for entry in found
        if entry.path.exists()
    ]
    entries.write_file(store / SIZES, "".join(lines))


def _scan_measured(store: Path) -> tuple[list[Entry], dict[Path, _Measure]]:
    """Return the entries, each measured unless the sizes file holds it.

    Also returns each entry's folder stats and size, for the sizes file.
    """
    known = _read_sizes(store)
    found: list[Entry] = []
    marks: dict[Path, _Measure] = {}
    for folder in _entry_folders(store):
        try:
            stat = folder.stat()
            mark = known.get(str(folder.relative_to(store)))
            if mark is not None and mark[:2] == (stat.st_ino, stat.st_ctime_ns):
                measured = mark[2]
            else:
                measured = _folder_size(folder)
            found.append(
                Entry(
                    path=folder,
                    key=folder.name,
                    kind=folder.parent.parent.name,
                    size=measured,
                    last_use=_last_use(store, folder),
                )
            )
            marks[folder] = (stat.st_ino, stat.st_ctime_ns, measured)
        except FileNotFoundError:
            continue
    return found, marks


def _scan(store: Path) -> list[Entry]:
    return _scan_measured(store)[0]


def size(store: Path) -> int:
    """Return the bytes the store's entries hold, vendor folders left out.

    Args:
        store: The store's folder.

    Returns:
        The sum of the sizes of every entry's files.
    """
    return sum(entry.size for entry in _scan(store))


def _remove_old(folder: Path, now: float) -> None:
    """Remove the folders of a kind of scratch that a day has passed."""
    if not folder.is_dir():
        return
    for path in folder.iterdir():
        try:
            if now - path.stat().st_mtime > STALE_SECONDS:
                shutil.rmtree(path, ignore_errors=True)
        except FileNotFoundError:
            continue


def _discard_entry(store: Path, path: Path) -> bool:
    """Discard an entry's folder and its use stamp; say whether it went."""
    gone = entries.discard(store, path)
    (store / entries.USED / path.name).unlink(missing_ok=True)
    return gone


def _expire_records(store: Path, now: float) -> tuple[int, int]:
    """Discard each pass record unused for longer than the expiry.

    Returns:
        How many records went, and the bytes they held.
    """
    removed = freed = 0
    for folder in _entry_folders(store, (RECORDS,)):
        try:
            if now - _last_use(store, folder) <= RECORD_EXPIRY_SECONDS:
                continue
            size = _folder_size(folder)
        except FileNotFoundError:
            continue
        if _discard_entry(store, folder):
            freed += size
            removed += 1
    return removed, freed


def _remove_entries(
    store: Path, found: list[Entry], target: int, now: float, keep_since: float
) -> Trimmed:
    """Discard the oldest used entries, never a pass record, to the target.

    An entry used in the grace before ``now``, or at or after ``keep_since``,
    stays.
    """
    total = sum(entry.size for entry in found)
    removed = freed = 0
    for entry in sorted(found, key=lambda each: (each.last_use, each.key)):
        if total <= target:
            break
        if (
            entry.kind == RECORDS
            or now - entry.last_use < GRACE_SECONDS
            or entry.last_use >= keep_since
        ):
            continue
        if _discard_entry(store, entry.path):
            total -= entry.size
            freed += entry.size
            removed += 1
    return Trimmed(removed=removed, freed=freed, size=total, cap_gb=0)


def trimmed_lately(store: Path, *, cap_gb: int, now: float | None = None) -> bool:
    """Whether the last full trim is recent and left room under the cap.

    Recent is less than RECENT_SECONDS before ``now``; room is more than
    RECENT_ROOM_PERCENT of the cap free. A run's trim may then skip its scan
    (store-trim-interval R1).
    """
    moment = time.time() if now is None else now
    try:
        fields = (store / LAST_TRIM).read_text(encoding="utf-8").split()
        when, size_left = float(fields[0]), int(fields[1])
    except (OSError, ValueError, IndexError):
        return False
    room = cap_gb * BYTES_PER_GB * RECENT_ROOM_PERCENT // 100
    return (
        0 <= moment - when < RECENT_SECONDS
        and size_left <= cap_gb * BYTES_PER_GB - room
    )


def _remember(
    store: Path,
    found: list[Entry],
    marks: dict[Path, _Measure],
    now: float,
    size_left: int,
) -> None:
    """Keep the entries' sizes, and when this full trim ended and the size it left."""
    _write_sizes(store, found, marks)
    path = store / LAST_TRIM
    staged = path.with_name(f"{LAST_TRIM}.{os.getpid()}")
    staged.write_text(f"{int(now)} {size_left}\n", encoding="utf-8")
    staged.replace(path)


def trim(
    store: Path,
    *,
    cap_gb: int,
    now: float | None = None,
    keep_since: float | None = None,
) -> Trimmed:
    """Remove the entries used longest ago while the store is near its cap.

    Pass records unused for 14 days go first, over the cap or not. Then,
    when the entries are over TRIGGER_PERCENT of the cap, entries go oldest
    use first until the store holds at most TARGET_PERCENT of the cap, so
    the trims of the next hour's runs can skip their scans (R1), never a
    pass record, never one used in the last hour and never one
    used since ``keep_since``, when given: a run that began then keeps what
    it used, however long it has run, so a whole-tree run's own trim never
    evicts its first entries (follow-up 8). Stages
    and trash folders a day old go too, a killed run's. A trim that finds
    another running does nothing and is ``skipped``.

    Args:
        store: The store's folder.
        cap_gb: The cap, in whole GB.
        now: The time to measure ages from; the current time by default.
        keep_since: When the run that trims began, in seconds since the
            epoch; entries used since then stay.

    Returns:
        What it removed, and the entries' size afterwards.
    """
    moment = time.time() if now is None else now
    with entries.try_locked(store, TRIM_LOCK) as acquired:
        if not acquired:
            return Trimmed(removed=0, freed=0, size=0, cap_gb=cap_gb, skipped=True)
        _remove_old(store / entries.STAGE, moment)
        _remove_old(store / entries.TRASH, moment)
        expired, expired_bytes = _expire_records(store, moment)
        found, marks = _scan_measured(store)
        total = sum(entry.size for entry in found)
        if total <= cap_gb * BYTES_PER_GB * TRIGGER_PERCENT // 100:
            _remember(store, found, marks, moment, total)
            return Trimmed(
                removed=expired,
                freed=expired_bytes,
                size=total,
                cap_gb=cap_gb,
            )
        target = cap_gb * BYTES_PER_GB * TARGET_PERCENT // 100
        kept = moment if keep_since is None else keep_since
        done = _remove_entries(store, found, target, moment, kept)
        _remember(store, found, marks, moment, done.size)
        if done.removed:
            (store / TRIMMED).touch()
        return Trimmed(
            removed=expired + done.removed,
            freed=expired_bytes + done.freed,
            size=done.size,
            cap_gb=cap_gb,
        )
