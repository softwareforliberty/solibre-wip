"""Test records: what a program that passed ran on, kept in the store."""

from __future__ import annotations

import shutil
from collections.abc import Sequence
from pathlib import Path

from tools.store import entries
from tools.store.errors import StoreError
from tools.store.key import record_key
from tools.store.programs import OBJECTS_FILE, PROGRAMS

RECORDS = "records"


def _read(path: Path) -> bytes:
    try:
        return path.read_bytes()
    except OSError as err:
        raise StoreError(f"cannot read {path}") from err


def _program_key(key_file: Path) -> str:
    return _read(key_file).decode("utf-8").strip()


def pass_key(program: Path, data: Path, image: str) -> str:
    """Return the key under which a pass of a program is recorded.

    Args:
        program: The program's key file.
        data: The file holding the sum of the test data.
        image: The id of the image the program ran in.

    Returns:
        The key, which names the program's entry, the data and the image.

    Raises:
        StoreError: If a file cannot be read.
    """
    return record_key(texts=[_program_key(program), image], files=[_read(data)])


def text_key(texts: Sequence[str], files: Sequence[Path]) -> str:
    """Return the key of a record that depends on texts and files.

    Args:
        texts: The text the record depends on.
        files: The files whose contents it depends on.

    Returns:
        The key.

    Raises:
        StoreError: If a file cannot be read.
    """
    return record_key(texts=texts, files=[_read(path) for path in files])


def _mark_program_used(store: Path, program_key: str) -> None:
    entries.use(store, program_key)
    listing = entries.entry_path(store, PROGRAMS, program_key) / OBJECTS_FILE
    if listing.is_file():
        for object_key in listing.read_text(encoding="utf-8").split():
            entries.use(store, object_key)


def todo(store: Path, programs: Sequence[Path], data: Path, image: str) -> list[Path]:
    """List the programs with no pass record, and mark the others used.

    Args:
        store: The store's folder.
        programs: The programs' key files.
        data: The file holding the sum of the test data.
        image: The id of the image the programs run in.

    Returns:
        The key files of the programs to run, in the order given.

    Raises:
        StoreError: If a file cannot be read.
    """
    digest = _read(data)
    pending: list[Path] = []
    for program in programs:
        program_key = _program_key(program)
        key = record_key(texts=[program_key, image], files=[digest])
        if entries.find(store, RECORDS, key) is None:
            pending.append(program)
            continue
        entries.use(store, key)
        _mark_program_used(store, program_key)
    return pending


def show(
    store: Path, programs: Sequence[Path], data: Path, image: str, name: str
) -> list[tuple[Path, str, Path | None]]:
    """Return each program's record key and the file its record holds.

    A program whose record holds the file is skipped by a run, so it and
    its objects are marked used, as ``todo`` does.

    Args:
        store: The store's folder.
        programs: The programs' key files.
        data: The file holding the sum of the test data.
        image: The id of the image the programs run in.
        name: The file's name in each record.

    Returns:
        One triple for each program, in order: its key file, its record's
        key, and the record's file of that name or ``None``.

    Raises:
        StoreError: If a file cannot be read.
    """
    digest = _read(data)
    shown: list[tuple[Path, str, Path | None]] = []
    for program in programs:
        program_key = _program_key(program)
        key = record_key(texts=[program_key, image], files=[digest])
        found = record_file(store, key, name)
        if found is not None:
            _mark_program_used(store, program_key)
        shown.append((program, key, found))
    return shown


def record_pass(store: Path, key: str, files: Sequence[Path]) -> None:
    """Record a pass under a key, keeping the files given with it.

    A record is never changed: when the key already has one, that one
    stays and the files are left out.

    Args:
        store: The store's folder.
        key: The record's key, such as ``pass_key``'s.
        files: Files to keep in the record, each under its own name.

    Raises:
        StoreError: If a file cannot be read.
    """
    if entries.find(store, RECORDS, key) is None:
        with entries.staged(store, "record") as stage:
            for path in files:
                if not path.is_file():
                    raise StoreError(f"cannot read {path}")
                shutil.copyfile(path, stage / path.name)
            entries.publish(store, RECORDS, key, stage)
    entries.use(store, key)


def record_file(store: Path, key: str, name: str) -> Path | None:
    """Return one file of a record, or ``None`` when it has none.

    Args:
        store: The store's folder.
        key: The record's key.
        name: The file's name, one path component.

    Returns:
        The file's path in the store, or ``None``.

    Raises:
        StoreError: If the name is not one path component.
    """
    if not name or "/" in name or name in (".", ".."):
        raise StoreError(f"bad file name '{name}'")
    found = entries.find(store, RECORDS, key)
    if found is None or not (found / name).is_file():
        return None
    entries.use(store, key)
    return found / name
