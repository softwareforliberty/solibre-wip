"""The store's plan command: which programs it can hand over as built."""

# Covers: mutation-build-reuse R1, R2, R9, R10; mutation-speed R1, R2
from __future__ import annotations

import os
import shutil
import stat
import time
from pathlib import Path

import pytest

from tools.store import entries, main, plans
from tools.store.errors import StoreError
from tools.store.unit_records import UnitCommand

IMAGE = "sha256:" + "1" * 64
_OLD = time.time() - 7200
_WRAPPER = """#!/bin/sh
exec cc "$@"
"""


class Tree:
    """Two programs of C units in a tree, which a build puts in a store."""

    def __init__(self, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
        self.store = tmp_path / "store"
        self.root = tmp_path / "root"
        self.work = tmp_path / "work"
        for folder in (self.root, self.work):
            folder.mkdir()
        self.compiler = tmp_path / "wrapper"
        self.compiler.write_text(_WRAPPER, encoding="utf-8")
        self.compiler.chmod(self.compiler.stat().st_mode | stat.S_IXUSR)
        self.write("a.c", "int a(void) { return 1; }\n")
        self.write("b.c", "int b(void) { return 2; }\n")
        self.write("main.c", "int a(void);\nint main(void) { return a(); }\n")
        self.write("other.c", "int main(void) { return 0; }\n")
        self.units = {"one": ["a", "main"], "two": ["b", "other"]}
        self.key_text = {"one": "mull one", "two": "mull two"}
        self.extra: dict[str, list[str]] = {"one": [], "two": []}
        # A program's shared key text and its mutated sources: its other
        # units are keyed by the shared text (mutation-speed R1).
        self.shared: dict[str, tuple[str, frozenset[str]]] = {}
        monkeypatch.chdir(tmp_path)

    def write(self, name: str, text: str) -> None:
        (self.root / name).write_text(text, encoding="utf-8")

    def key_file(self, unit: str, program: str) -> Path:
        return self.work / program / f"{unit}.key"

    def unit_argv(self, unit: str) -> list[str]:
        return [
            str(self.compiler),
            "-c",
            "-o",
            f"{unit}.o",
            str(self.root / f"{unit}.c"),
        ]

    def link_argv(self, program: str) -> list[str]:
        keys = [str(self.key_file(unit, program)) for unit in self.units[program]]
        output = ["-o", str(self.work / f"{program}.exe")]
        return [str(self.compiler), *output, *keys, *self.extra[program]]

    def text_for(self, program: str, unit: str) -> str:
        """The key text a build gives the program's unit."""
        shared, mutated = self.shared.get(program, ("", frozenset()))
        if shared and str(self.root / f"{unit}.c") not in mutated:
            return shared
        return self.key_text[program]

    def program_keys(self, program: str) -> plans.ProgramKeys:
        shared, mutated = self.shared.get(program, ("", frozenset()))
        return plans.ProgramKeys(self.key_text[program], shared, mutated)

    def run(self, args: list[str]) -> int:
        return main(["--store", str(self.store), *args])

    def build(self, program: str, *, record: bool = True) -> None:
        """Compile the program's units and link it, as a build would."""
        options = ["--image", IMAGE, "--root", str(self.root)] if record else []
        for unit in self.units[program]:
            key_file = self.key_file(unit, program)
            command = ["compile", "--unit", str(key_file)]
            command += ["--deps", str(key_file.with_suffix(".d"))]
            command += ["--key-text", self.text_for(program, unit), *options, "--"]
            assert self.run([*command, *self.unit_argv(unit)]) == 0
        link = ["link", "--program", str(self.work / f"{program}.key")]
        link += ["--exe", str(self.work / f"{program}.exe"), "--"]
        assert self.run([*link, *self.link_argv(program)]) == 0

    def make_library(self) -> Path:
        """Archive the first program's first unit, and return its key file."""
        library = self.work / "libz.key"
        first = self.key_file(self.units["one"][0], "one")
        link = ["link", "--program", str(library), "--exe", str(self.work / "libz.a")]
        assert self.run([*link, "--archive", "--", "ar", "rcs", str(first)]) == 0
        return library

    def program_key(self, program: str) -> str:
        return (self.work / f"{program}.key").read_text(encoding="utf-8").strip()

    def unit_object(self, unit: str, program: str) -> str:
        return self.key_file(unit, program).read_text(encoding="utf-8").strip()

    def description(self, program: str) -> plans.ProgramBuild:
        units = [
            UnitCommand(self.key_file(unit, program), tuple(self.unit_argv(unit)))
            for unit in self.units[program]
        ]
        return plans.ProgramBuild(program, units, self.link_argv(program))

    def plan(self, *builds: plans.ProgramBuild) -> dict[str, str | None]:
        wanted = builds or tuple(self.description(name) for name in self.units)
        keys = {name: self.program_keys(name) for name in self.key_text}
        return dict(plans.plan(self.store, self.root, IMAGE, keys, wanted))

    def used(self, key: str) -> float:
        return (self.store / entries.USED / key).stat().st_mtime

    def age_marks(self) -> None:
        for stamp in (self.store / entries.USED).iterdir():
            os.utime(stamp, (_OLD, _OLD))


@pytest.fixture
def fresh(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Tree:
    return Tree(tmp_path, monkeypatch)


@pytest.fixture
def tree(fresh: Tree) -> Tree:
    fresh.build("one")
    fresh.build("two")
    return fresh


def test_an_unchanged_tree_reuses_every_program_by_its_key(tree: Tree) -> None:
    assert tree.plan() == {
        "one": tree.program_key("one"),
        "two": tree.program_key("two"),
    }


def test_a_changed_source_builds_its_program_and_reuses_the_other(tree: Tree) -> None:
    tree.write("a.c", "int a(void) { return 3; }\n")

    assert tree.plan() == {"one": None, "two": tree.program_key("two")}


def test_units_built_without_records_are_built(fresh: Tree) -> None:
    fresh.build("one", record=False)

    assert fresh.plan() == {"one": None, "two": None}


def test_other_key_text_of_a_program_builds_it(tree: Tree) -> None:
    tree.key_text["one"] = "mull changed"

    assert tree.plan() == {"one": None, "two": tree.program_key("two")}


def _share(tree: Tree, program: str, mutated: str) -> None:
    tree.shared[program] = ("mull shared", frozenset({str(tree.root / mutated)}))


def test_units_other_than_the_mutated_source_are_found_by_the_shared_key(
    fresh: Tree,
) -> None:
    _share(fresh, "one", "main.c")
    fresh.build("one")

    assert fresh.plan()["one"] == fresh.program_key("one")


def test_a_program_planned_without_the_shared_key_misses_its_shared_units(
    fresh: Tree,
) -> None:
    _share(fresh, "one", "main.c")
    fresh.build("one")
    del fresh.shared["one"]

    assert fresh.plan()["one"] is None


def test_another_programs_key_text_still_finds_the_shared_units(fresh: Tree) -> None:
    _share(fresh, "one", "main.c")
    fresh.build("one")
    shared_object = fresh.unit_object("a", "one")
    fresh.key_text["one"] = "mull another program"
    fresh.build("one")

    assert fresh.unit_object("a", "one") == shared_object
    assert fresh.plan()["one"] == fresh.program_key("one")


def test_the_mutated_source_is_keyed_by_the_programs_own_text(fresh: Tree) -> None:
    _share(fresh, "one", "main.c")
    fresh.build("one")
    fresh.key_text["one"] = "mull changed"

    assert fresh.plan()["one"] is None


def test_a_unit_added_to_a_program_builds_it(tree: Tree) -> None:
    tree.write("c.c", "int c(void) { return 4; }\n")
    tree.units["one"].append("c")

    assert tree.plan() == {"one": None, "two": tree.program_key("two")}


def test_a_changed_compile_command_builds_the_program(tree: Tree) -> None:
    first = tree.description("one")
    unit = UnitCommand(first.units[0].key_file, (*first.units[0].argv, "-DX=1"))
    changed = plans.ProgramBuild("one", [unit, *first.units[1:]], first.link_argv)

    assert tree.plan(changed) == {"one": None}


def test_a_program_the_store_lacks_is_built(tree: Tree) -> None:
    entry = entries.entry_path(tree.store, "programs", tree.program_key("one"))
    shutil.rmtree(entry)

    assert tree.plan() == {"one": None, "two": tree.program_key("two")}


def test_an_object_the_store_lacks_builds_the_program(tree: Tree) -> None:
    entry = entries.entry_path(tree.store, "objects", tree.unit_object("a", "one"))
    shutil.rmtree(entry)

    assert tree.plan() == {"one": None, "two": tree.program_key("two")}


def test_unit_records_the_store_lacks_build_the_programs(tree: Tree) -> None:
    for entry in (tree.store / "units").glob("??/*"):
        shutil.rmtree(entry)

    assert tree.plan() == {"one": None, "two": None}


def test_a_key_file_that_names_nothing_builds_the_program(tree: Tree) -> None:
    tree.extra["one"] = [str(tree.work / "missing.key")]

    assert tree.plan() == {"one": None, "two": tree.program_key("two")}


def test_a_changed_library_builds_the_program(fresh: Tree, tmp_path: Path) -> None:
    library = tmp_path / "libs" / "libx.a"
    library.parent.mkdir()
    library.write_bytes(b"")
    fresh.extra["two"] = [f"-L{library.parent}", "-lx"]
    fresh.build("two")
    assert fresh.plan() == {"one": None, "two": fresh.program_key("two")}

    library.write_bytes(b"changed")

    assert fresh.plan() == {"one": None, "two": None}


def test_a_changed_library_program_builds_the_program(fresh: Tree) -> None:
    fresh.build("one")
    fresh.extra["two"] = [str(fresh.make_library())]
    fresh.build("two")
    assert fresh.plan()["two"] == fresh.program_key("two")

    fresh.write("a.c", "int a(void) { return 5; }\n")
    fresh.build("one")
    fresh.make_library()

    assert fresh.plan()["two"] is None


def test_a_reused_program_marks_what_it_read_used(tree: Tree) -> None:
    library = tree.make_library()
    library_key = library.read_text(encoding="utf-8").strip()
    tree.extra["two"] = [str(library)]
    tree.build("two")
    tree.age_marks()

    tree.plan()

    marked = [tree.unit_object("a", "one"), tree.unit_object("b", "two"), library_key]
    assert all(tree.used(key) > _OLD + 3600 for key in marked)
    records = list((tree.store / "units").glob("??/*"))
    assert len(records) == 8
    assert all(tree.used(record.name) > _OLD + 3600 for record in records)


def _encode(builds: list[plans.ProgramBuild]) -> bytes:
    """Write descriptions as the Makefile prints them."""
    words: list[str] = []
    for build in builds:
        words += ["program", build.name]
        for unit in build.units:
            words += ["unit", str(unit.key_file), str(len(unit.argv)), *unit.argv]
        words += ["link", str(len(build.link_argv)), *build.link_argv]
    return "".join(f"{word}\0" for word in words).encode()


def test_descriptions_are_read_back_as_they_were_printed(tree: Tree) -> None:
    builds = [tree.description("one"), tree.description("two")]

    assert plans.parse_builds(_encode(builds)) == builds


def test_a_word_holding_a_newline_or_a_space_is_one_word() -> None:
    unit = UnitCommand(Path("a b.key"), ("cc", "-DX=1\n2", "x"))
    build = plans.ProgramBuild("p", [unit], ["cc", "a b.key"])

    assert plans.parse_builds(_encode([build])) == [build]


_UNIT = "unit\0a.key\0"


@pytest.mark.parametrize(
    "text",
    [
        "program\0",
        "program\0p\0",
        "program\0p\0link\01\0cc\0",
        f"program\0p\0{_UNIT}x\0cc\0",
        f"program\0p\0{_UNIT}2\0cc\0",
        f"program\0p\0{_UNIT}0\0",
        f"program\0p\0{_UNIT}1\0cc\0link\02\0cc\0",
        f"{_UNIT}1\0cc\0",
        "other\0",
        f"program\0p\0{_UNIT}1\0cc\0link\01\0cc",
    ],
)
def test_malformed_descriptions_are_a_usage_error(text: str) -> None:
    with pytest.raises(StoreError):
        plans.parse_builds(text.encode())


def test_no_descriptions_is_no_programs() -> None:
    assert plans.parse_builds(b"") == []


def test_keys_are_a_program_and_the_rest_of_its_line() -> None:
    text = "one key with spaces\ntwo\n\nthree abc\n"

    assert plans.parse_keys(text) == {
        "one": "key with spaces",
        "two": "",
        "three": "abc",
    }


def test_shared_keys_are_a_program_its_mutated_sources_and_the_shared_text() -> None:
    text = "one a.c,b.c shared text\ntwo c.c\n\n"

    assert plans.parse_shared(text) == {
        "one": ("shared text", frozenset({"a.c", "b.c"})),
        "two": ("", frozenset({"c.c"})),
    }


def _plan_command(tree: Tree, tmp_path: Path) -> list[str]:
    builds = tmp_path / "builds"
    builds.write_bytes(_encode([tree.description("one"), tree.description("two")]))
    keys = tmp_path / "keys"
    keys.write_text(
        "".join(f"{name} {text}\n" for name, text in tree.key_text.items()),
        encoding="utf-8",
    )
    command = ["plan", "--image", IMAGE, "--root", str(tree.root)]
    return [*command, "--keys", str(keys), "--builds", str(builds)]


def test_the_command_prints_each_program_and_its_key_or_a_dash(
    tree: Tree, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    tree.write("a.c", "int a(void) { return 3; }\n")
    capsys.readouterr()

    status = tree.run(_plan_command(tree, tmp_path))

    assert status == 0
    assert capsys.readouterr().out == f"one -\ntwo {tree.program_key('two')}\n"


def test_the_command_takes_each_programs_key_text_from_the_keys_file(
    tree: Tree, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    command = _plan_command(tree, tmp_path)
    (tmp_path / "keys").write_text("one other\ntwo mull two\n", encoding="utf-8")
    capsys.readouterr()

    assert tree.run(command) == 0

    assert capsys.readouterr().out == f"one -\ntwo {tree.program_key('two')}\n"


def test_the_command_keys_other_units_by_the_shared_file(
    fresh: Tree, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    _share(fresh, "one", "main.c")
    fresh.build("one")
    fresh.build("two")
    command = _plan_command(fresh, tmp_path)
    shared = tmp_path / "shared"
    shared.write_text(f"one {fresh.root / 'main.c'} mull shared\n", encoding="utf-8")
    capsys.readouterr()

    assert fresh.run([*command, "--shared", str(shared)]) == 0

    assert capsys.readouterr().out == (
        f"one {fresh.program_key('one')}\ntwo {fresh.program_key('two')}\n"
    )


def test_a_malformed_description_is_status_2_and_prints_nothing(
    tree: Tree, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    command = _plan_command(tree, tmp_path)
    (tmp_path / "builds").write_bytes(b"program\0one\0")
    capsys.readouterr()

    assert tree.run(command) == 2

    captured = capsys.readouterr()
    assert captured.out == ""
    assert captured.err == "store: malformed build description\n"


def test_a_file_that_cannot_be_read_is_status_2(tree: Tree, tmp_path: Path) -> None:
    command = _plan_command(tree, tmp_path)
    (tmp_path / "keys").unlink()

    assert tree.run(command) == 2


@pytest.mark.parametrize("dropped", ["--image", "--root", "--keys", "--builds"])
def test_the_command_without_an_option_is_a_usage_error(
    tree: Tree, tmp_path: Path, capsys: pytest.CaptureFixture[str], dropped: str
) -> None:
    command = _plan_command(tree, tmp_path)
    at = command.index(dropped)
    del command[at : at + 2]

    assert tree.run(command) == 2
    assert capsys.readouterr().err.startswith("store: usage: plan")
