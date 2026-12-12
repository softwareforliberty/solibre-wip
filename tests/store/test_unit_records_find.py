"""Finding a unit's object along its chain of unit records."""

from __future__ import annotations

import gzip
import hashlib
from collections.abc import Sequence
from pathlib import Path

import pytest

from tools.store import entries, unit_records
from tools.store.key import unit_object_key, unit_record_child_key
from tools.store.unit_records import (
    Access,
    Found,
    Input,
    UnitCommand,
    Values,
)

IMAGE = "sha256:" + "1" * 64
OBJECT = "cd" + "1" * 62


def digest_of(lines: list[str]) -> str:
    return hashlib.sha256("".join(f"{line}\n" for line in lines).encode()).hexdigest()


class Tree:
    """A temporary tree, one unit over it, and a store to record into."""

    def __init__(self, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
        self.store = tmp_path / "store"
        self.root = tmp_path / "root"
        self.root.mkdir()
        (self.root / "a.h").write_text("one", encoding="utf-8")
        self.inputs = [
            Input(Access.CONTENT, str(self.root / "a.h")),
            Input(Access.PRESENCE, str(self.root / "gone.h")),
            Input(Access.LISTING, str(self.root)),
        ]
        self.unit = UnitCommand(tmp_path / "x.key", ("cc", "-c", "x.c"))
        self.env: dict[str, str] = {}
        monkeypatch.chdir(tmp_path)

    def root_key(self) -> str:
        return unit_records.root_key(self.unit, self.root, IMAGE, self.env)

    def find(self, key_text: Sequence[str] = ("t",)) -> Found:
        return unit_records.find(
            self.store, self.unit, self.root, IMAGE, self.env, key_text, Values()
        )

    def record(self, at_key: str | None = None) -> None:
        key = at_key or self.root_key()
        unit_records.record(self.store, key, self.inputs, Values())

    def record_entry(self, key: str) -> Path:
        return entries.entry_path(self.store, "units", key)

    def make_object(self, key: str = OBJECT) -> None:
        entries.entry_path(self.store, "objects", key).mkdir(parents=True)

    def used(self, key: str) -> bool:
        return (self.store / "used" / key).exists()

    def miss(self) -> Found:
        return Found(record=None, end=self.root_key(), object_key=None)


@pytest.fixture
def tree(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Tree:
    return Tree(tmp_path, monkeypatch)


# Covers: mutation-build-reuse R3, R9
def test_a_unit_with_no_record_ends_the_chain_at_its_root_key(tree: Tree) -> None:
    assert tree.find() == tree.miss()


# Covers: mutation-build-reuse R3, R10
def test_a_matching_record_with_an_object_record_finds_the_object(tree: Tree) -> None:
    tree.record()
    unit_records.record_object(tree.store, tree.root_key(), ["t"], OBJECT)
    tree.make_object()

    assert tree.find() == Found(
        record=tree.root_key(), end=tree.root_key(), object_key=OBJECT
    )


# Covers: mutation-build-reuse R6, R10
def test_a_matching_record_whose_object_record_is_for_other_text_finds_no_object(
    tree: Tree,
) -> None:
    tree.record()
    unit_records.record_object(tree.store, tree.root_key(), ["other"], OBJECT)
    tree.make_object()

    found = tree.find()

    assert (found.record, found.object_key) == (tree.root_key(), None)


# Covers: mutation-build-reuse R9
def test_an_object_record_whose_object_is_gone_finds_no_object(tree: Tree) -> None:
    tree.record()
    unit_records.record_object(tree.store, tree.root_key(), ["t"], OBJECT)

    found = tree.find()

    assert (found.record, found.object_key) == (tree.root_key(), None)


# Covers: mutation-build-reuse R3
def test_a_changed_input_follows_the_chain_to_the_child_of_the_digest(
    tree: Tree,
) -> None:
    tree.record()
    (tree.root / "a.h").write_text("changed", encoding="utf-8")
    now = unit_records.input_lines(tree.inputs, Values())

    found = tree.find()

    assert found.record is None
    assert found.end == unit_record_child_key(tree.root_key(), digest_of(now))
    assert found.object_key is None


# Covers: mutation-build-reuse R3, R8
def test_a_record_made_at_the_end_of_the_chain_is_found_next_time(tree: Tree) -> None:
    tree.record()
    (tree.root / "a.h").write_text("changed", encoding="utf-8")
    end = tree.find().end
    tree.record(end)
    unit_records.record_object(tree.store, end, ["t"], OBJECT)
    tree.make_object()

    assert tree.find() == Found(record=end, end=end, object_key=OBJECT)


# Covers: mutation-build-reuse R3
def test_the_first_record_matches_again_when_the_input_is_changed_back(
    tree: Tree,
) -> None:
    tree.record()
    (tree.root / "a.h").write_text("changed", encoding="utf-8")
    tree.record(tree.find().end)
    (tree.root / "a.h").write_text("one", encoding="utf-8")

    assert tree.find().record == tree.root_key()


# Covers: mutation-build-reuse R10
def test_every_entry_read_is_marked_used(tree: Tree) -> None:
    tree.record()
    object_record = unit_object_key(tree.root_key(), ["t"])
    unit_records.record_object(tree.store, tree.root_key(), ["t"], OBJECT)
    tree.make_object()

    tree.find()

    assert tree.used(tree.root_key())
    assert tree.used(object_record)
    assert tree.used(OBJECT)


# Covers: mutation-build-reuse R10
def test_a_record_passed_on_the_way_is_marked_used(tree: Tree) -> None:
    tree.record()
    (tree.root / "a.h").write_text("changed", encoding="utf-8")

    tree.find()

    assert tree.used(tree.root_key())


# Covers: mutation-build-reuse R9
def test_a_record_that_cannot_be_read_is_a_miss(tree: Tree) -> None:
    tree.record()
    (tree.record_entry(tree.root_key()) / "inputs").write_bytes(b"not gzip")

    assert tree.find() == tree.miss()


# Covers: mutation-build-reuse R9
def test_a_record_with_a_line_that_is_not_an_input_is_a_miss(tree: Tree) -> None:
    tree.record()
    inputs = tree.record_entry(tree.root_key()) / "inputs"
    inputs.write_bytes(gzip.compress(b"nonsense\tx\n"))

    assert tree.find() == tree.miss()


# Covers: mutation-build-reuse R9
def test_a_path_whose_value_cannot_be_read_is_a_miss(tree: Tree) -> None:
    tree.record()
    lines = f"listing\t{tree.root / 'gone'}\n"
    inputs = tree.record_entry(tree.root_key()) / "inputs"
    inputs.write_bytes(gzip.compress(lines.encode()))

    assert tree.find() == tree.miss()


# Covers: mutation-build-reuse R2
def test_a_set_variable_of_the_preprocessor_moves_the_unit_to_another_chain(
    tree: Tree,
) -> None:
    tree.record()
    first = tree.root_key()
    assert tree.find().record == first

    tree.env = {"CPATH": "/elsewhere"}

    assert tree.find() == tree.miss()
    assert tree.root_key() != first


# Covers: mutation-build-reuse R2
def test_another_variable_of_the_environment_changes_nothing(tree: Tree) -> None:
    tree.record()

    tree.env = {"HOME": "/x", "PATH": "/bin"}

    assert tree.find().record == tree.root_key()


# Covers: mutation-build-reuse R2
def test_a_folder_link_pointed_at_another_copy_misses(tree: Tree) -> None:
    (tree.root / "v1").mkdir()
    (tree.root / "v1" / "b.h").write_text("same", encoding="utf-8")
    (tree.root / "v2").mkdir()
    (tree.root / "v2" / "b.h").write_text("other", encoding="utf-8")
    link = tree.root / "inc"
    link.symlink_to(tree.root / "v1")
    tree.inputs = [Input(Access.CONTENT, str(link / "b.h"))]
    tree.record()
    assert tree.find().record == tree.root_key()

    link.unlink()
    link.symlink_to(tree.root / "v2")

    assert tree.find().record is None


# Covers: mutation-build-reuse R9
@pytest.mark.parametrize("content", [None, b"not a key", b"\xff\xfe"])
def test_a_unit_object_record_that_is_unreadable_names_no_object(
    tree: Tree, content: bytes | None
) -> None:
    tree.record()
    unit_records.record_object(tree.store, tree.root_key(), ["t"], OBJECT)
    tree.make_object()
    key = unit_object_key(tree.root_key(), ["t"])
    named = tree.record_entry(key) / "object"
    if content is None:
        named.unlink()
    else:
        named.write_bytes(content)

    assert tree.find().object_key is None


# Covers: mutation-build-reuse R9
def test_a_digest_that_is_not_text_is_a_miss(tree: Tree) -> None:
    tree.record()
    (tree.record_entry(tree.root_key()) / "digest").write_bytes(b"\xff\xfe")

    assert tree.find() == tree.miss()


# Covers: mutation-build-reuse R9
def test_an_inputs_line_with_no_tab_is_a_miss(tree: Tree) -> None:
    tree.record()
    inputs = tree.record_entry(tree.root_key()) / "inputs"
    inputs.write_bytes(gzip.compress(b"content\n"))

    assert tree.find() == tree.miss()
