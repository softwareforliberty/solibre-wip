"""Unit records: made, published whole and found by what a unit read."""

# Covers: mutation-build-reuse R8, R11
from __future__ import annotations

import gzip
import hashlib
from pathlib import Path

from tools.store import entries, unit_records
from tools.store.key import unit_object_key
from tools.store.unit_records import Access, Input, Values

KEY = "ab" + "0" * 62


def a_tree(tmp_path: Path) -> tuple[Path, list[Input]]:
    root = tmp_path / "root"
    root.mkdir()
    (root / "a.h").write_text("one", encoding="utf-8")
    inputs = [
        Input(Access.CONTENT, str(root / "a.h")),
        Input(Access.PRESENCE, str(root / "gone.h")),
        Input(Access.LISTING, str(root)),
    ]
    return root, inputs


def digest_of(lines: list[str]) -> str:
    return hashlib.sha256("".join(f"{line}\n" for line in lines).encode()).hexdigest()


def test_a_record_holds_the_inputs_and_their_digest(tmp_path: Path) -> None:
    store = tmp_path / "store"
    root, inputs = a_tree(tmp_path)
    values = Values()

    assert unit_records.record(store, KEY, inputs, values) is True

    entry = entries.find(store, "units", KEY)
    assert entry is not None
    lines = unit_records.input_lines(inputs, values)
    text = gzip.decompress((entry / "inputs").read_bytes()).decode()
    assert text.splitlines() == [line.rsplit("\t", 1)[0] for line in lines]
    assert f"content\t{root / 'a.h'}" in text.splitlines()
    assert (entry / "digest").read_text(encoding="utf-8") == digest_of(lines)


def test_a_record_leaves_no_stage_behind(tmp_path: Path) -> None:
    store = tmp_path / "store"
    _root, inputs = a_tree(tmp_path)

    unit_records.record(store, KEY, inputs, Values())

    assert list((store / "stage").iterdir()) == []


def test_a_key_that_has_an_entry_keeps_it(tmp_path: Path) -> None:
    store = tmp_path / "store"
    root, inputs = a_tree(tmp_path)
    unit_records.record(store, KEY, inputs, Values())
    first = (store / "units" / "ab" / KEY / "digest").read_text(encoding="utf-8")
    (root / "a.h").write_text("two", encoding="utf-8")

    assert unit_records.record(store, KEY, inputs, Values()) is False

    entry = store / "units" / "ab" / KEY
    assert (entry / "digest").read_text(encoding="utf-8") == first
    assert list((store / "stage").iterdir()) == []


def test_an_object_record_names_the_object_key_under_its_own_key(
    tmp_path: Path,
) -> None:
    store = tmp_path / "store"
    object_key = "cd" + "1" * 62

    published = unit_records.record_object(store, KEY, ["mull text"], object_key)

    assert published is True
    entry = entries.find(store, "units", unit_object_key(KEY, ["mull text"]))
    assert entry is not None
    assert (entry / "object").read_text(encoding="utf-8") == object_key


def test_an_object_record_that_exists_keeps_its_object(tmp_path: Path) -> None:
    store = tmp_path / "store"
    unit_records.record_object(store, KEY, ["t"], "cd" + "1" * 62)

    assert unit_records.record_object(store, KEY, ["t"], "ef" + "2" * 62) is False

    entry = entries.find(store, "units", unit_object_key(KEY, ["t"]))
    assert entry is not None
    assert (entry / "object").read_text(encoding="utf-8") == "cd" + "1" * 62


def test_two_records_of_one_key_leave_one_whole_entry(tmp_path: Path) -> None:
    store = tmp_path / "store"
    _root, inputs = a_tree(tmp_path)

    results = [unit_records.record(store, KEY, inputs, Values()) for _ in range(2)]

    assert results == [True, False]
    entry = store / "units" / "ab" / KEY
    assert sorted(path.name for path in entry.iterdir()) == ["digest", "inputs"]
