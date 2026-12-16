"""The store's link command, with a stand-in compiler and archiver."""

# Covers: shared-store R18, R20, R35, audit-fixes R5, mutation-build-reuse R5
from __future__ import annotations

import sys
from collections.abc import Callable, Sequence
from pathlib import Path

import pytest

from tools.store import entries, main, programs
from tools.store.errors import StoreError


class Program:
    """Two units compiled into the store, and a program linked from them."""

    def __init__(self, tmp_path: Path, compiler: Path) -> None:
        self.tmp_path = tmp_path
        self.store = tmp_path / "store"
        self.work = tmp_path / "work"
        self.work.mkdir()
        self.compiler = compiler
        self.archiver = compiler.with_name("stubar")
        self.log = tmp_path / "compiles.log"
        self.units = [
            self.compile_unit("a", "int a;\n"),
            self.compile_unit("b", "int b;\n"),
        ]
        self.key_file = self.work / "prog.key"
        self.exe = self.work / "prog"

    def compile_unit(self, name: str, text: str) -> Path:
        """Compile one source into the store, and return its key file."""
        source = self.tmp_path / f"{name}.cc"
        source.write_text(text, encoding="utf-8")
        unit = self.work / f"{name}.key"
        command = ["--store", str(self.store), "compile", "--unit", str(unit)]
        command += ["--deps", str(self.work / f"{name}.d"), "--"]
        status = main([*command, str(self.compiler), "-c", str(source)])
        assert status == 0
        return unit

    def link(
        self, *inputs: str | Path, archive: bool = False, key_text: str | None = None
    ) -> int:
        """Run `link` on the units, then on any other inputs."""
        names = [str(unit) for unit in self.units]
        tool = self.archiver if archive else self.compiler
        command = ["--store", str(self.store), "link", "--program", str(self.key_file)]
        command += ["--exe", str(self.exe)]
        command += ["--archive"] if archive else []
        command += [] if key_text is None else ["--key-text", key_text]
        command += ["--", str(tool)]
        command += ["rcs"] if archive else []
        return main([*command, *names, *map(str, inputs)])

    def links(self) -> int:
        lines = self.log.read_text(encoding="utf-8").splitlines()
        return len([line for line in lines if not line.endswith(".o")])

    def key(self) -> str:
        return self.key_file.read_text(encoding="utf-8").strip()

    def entry(self) -> Path:
        found = entries.find(self.store, "programs", self.key())
        assert found is not None
        return found


@pytest.fixture
def program(tmp_path: Path, stub_compiler: Path) -> Program:
    return Program(tmp_path, stub_compiler)


def test_a_miss_links_once_and_publishes_the_program(program: Program) -> None:
    assert program.link() == 0

    assert (program.entry() / "program").read_text(encoding="utf-8") == (
        "int a;\nint b;\n"
    )
    assert program.links() == 1


def test_the_entry_names_its_objects_in_link_order(program: Program) -> None:
    program.link()

    keys = [unit.read_text(encoding="utf-8").strip() for unit in program.units]
    objects = (program.entry() / "objects").read_text(encoding="utf-8")
    assert objects.split() == keys


def test_the_program_is_a_link_to_the_entrys_file(program: Program) -> None:
    program.link()

    assert program.exe.is_symlink()
    assert program.exe.resolve() == (program.entry() / "program").resolve()


def test_a_miss_prints_the_link_command(
    program: Program, capsys: pytest.CaptureFixture[str]
) -> None:
    capsys.readouterr()

    program.link()

    printed = capsys.readouterr().out.splitlines()
    assert len(printed) == 1
    assert printed[0].startswith(f"{program.compiler} {program.units[0]} ")


def test_a_hit_links_nothing_and_prints_nothing(
    program: Program, capsys: pytest.CaptureFixture[str]
) -> None:
    program.link()
    capsys.readouterr()

    assert program.link() == 0

    assert program.links() == 1
    assert capsys.readouterr().out == ""


def test_the_output_the_command_names_is_no_input_of_its_key(
    program: Program,
) -> None:
    program.link("-o", program.exe)
    first = program.key()

    program.link("-o", program.exe)

    assert program.key() == first
    assert program.links() == 1


def test_a_hit_replaces_the_programs_link_by_a_new_one(program: Program) -> None:
    program.link()
    program.exe.unlink()
    program.exe.write_text("a stale copy\n", encoding="utf-8")

    program.link()

    assert program.exe.is_symlink()
    assert program.exe.read_text(encoding="utf-8") == "int a;\nint b;\n"


def test_the_key_file_and_its_fragment_name_the_entry(program: Program) -> None:
    program.link()

    fragment = program.work / "prog.entry.d"
    assert fragment.read_text(encoding="utf-8") == (
        f"{program.key_file}: {program.entry()}\n"
    )


def test_a_link_marks_the_program_and_its_objects_used(program: Program) -> None:
    program.link()

    used = {path.name for path in (program.store / "used").iterdir()}
    objects = (program.entry() / "objects").read_text(encoding="utf-8").split()
    assert {program.key(), *objects} <= used


def test_a_changed_object_misses(program: Program) -> None:
    program.link()
    first = program.key()
    program.units[1] = program.compile_unit("b", "int changed;\n")

    program.link()

    assert program.key() != first
    assert program.links() == 2


def test_a_key_text_that_changed_misses(program: Program) -> None:
    program.link(key_text="one")
    first = program.key()

    program.link(key_text="two")

    assert program.key() != first


def test_the_order_of_the_objects_changes_the_program(program: Program) -> None:
    program.link()
    first = program.key()
    program.units.reverse()

    program.link()

    assert program.key() != first


def test_a_library_that_changed_misses(program: Program) -> None:
    library = program.tmp_path / "libx.a"
    library.write_text("one\n", encoding="utf-8")
    program.link(library)
    first = program.key()

    library.write_text("two\n", encoding="utf-8")
    program.link(library)

    assert program.key() != first
    assert (program.entry() / "program").read_text(encoding="utf-8").endswith("two\n")


def test_a_library_named_with_l_is_found_in_the_l_folders_and_its_content_counts(
    program: Program,
) -> None:
    folder = program.tmp_path / "libs"
    folder.mkdir()
    (folder / "libx.so").write_text("one\n", encoding="utf-8")
    program.link(f"-L{folder}", "-lx")
    first = program.key()

    (folder / "libx.so").write_text("two\n", encoding="utf-8")
    program.link(f"-L{folder}", "-lx")

    assert program.key() != first
    assert program.links() == 2


def _key_after_changing(program: Program, changed: Path, *arguments: str) -> bool:
    """Link, change one file's bytes, link again, and say whether the key moved."""
    program.link(*arguments)
    first = program.key()
    changed.write_text("changed\n", encoding="utf-8")
    program.link(*arguments)
    return program.key() != first


def _library(folder: Path, name: str) -> Path:
    folder.mkdir(exist_ok=True)
    path = folder / name
    path.write_text("one\n", encoding="utf-8")
    return path


def test_an_l_folder_given_as_its_own_argument_is_searched(program: Program) -> None:
    library = _library(program.tmp_path / "libs", "libx.so")

    assert _key_after_changing(program, library, "-L", str(library.parent), "-lx")


def test_an_archive_is_found_when_no_shared_library_is_there(program: Program) -> None:
    library = _library(program.tmp_path / "libs", "libx.a")

    assert _key_after_changing(program, library, f"-L{library.parent}", "-lx")


def test_a_shared_library_wins_over_an_archive_in_one_folder(program: Program) -> None:
    folder = program.tmp_path / "libs"
    _library(folder, "libx.so")
    archive = _library(folder, "libx.a")

    assert not _key_after_changing(program, archive, f"-L{folder}", "-lx")


def test_the_first_l_folder_that_holds_a_library_wins(program: Program) -> None:
    _library(program.tmp_path / "one", "libx.so")
    second = _library(program.tmp_path / "two", "libx.so")
    folders = [f"-L{program.tmp_path / 'one'}", f"-L{program.tmp_path / 'two'}"]

    assert not _key_after_changing(program, second, *folders, "-lx")


def test_a_bare_l_is_not_a_library_name(program: Program) -> None:
    folder = program.tmp_path / "libs"
    library = _library(folder, "lib.so")

    assert not _key_after_changing(program, library, f"-L{folder}", "-l")


def test_a_library_that_no_l_folder_holds_is_left_to_the_linker(
    program: Program,
) -> None:
    assert program.link("-lnowhere") == 0


def test_a_program_library_named_by_its_key_file_is_linked_in(
    program: Program,
) -> None:
    program.key_file = program.work / "libz.key"
    program.exe = program.work / "libz.a"
    program.link(archive=True)
    library = program.key_file
    program.key_file = program.work / "prog.key"
    program.exe = program.work / "prog"

    assert program.link(library) == 0

    assert (program.entry() / "program").read_text(encoding="utf-8") == (
        "int a;\nint b;\nint a;\nint b;\n"
    )


def test_an_archive_is_made_by_the_archiver(program: Program) -> None:
    assert program.link(archive=True) == 0

    assert (program.entry() / "program").read_text(encoding="utf-8") == (
        "int a;\nint b;\n"
    )
    assert program.links() == 1


def test_an_archive_and_a_program_of_alike_inputs_are_two_entries(
    program: Program,
) -> None:
    program.link()
    first = program.key()

    program.link(archive=True)

    assert program.key() != first


def test_an_archive_made_by_another_archiver_is_another_entry(
    program: Program,
) -> None:
    program.link(archive=True)
    first = program.key()
    with program.archiver.open("a", encoding="utf-8") as handle:
        handle.write("# a new build of the archiver\n")

    program.link(archive=True)

    assert program.key() != first
    assert program.links() == 2


def test_a_shared_library_is_a_program_linked_with_shared(program: Program) -> None:
    program.link()
    first = program.key()

    assert program.link("-shared", "-Wl,-soname,libx.so.1") == 0

    assert program.key() != first
    assert program.entry().is_dir()


def test_a_program_linked_with_another_linker_is_another_entry(
    program: Program,
) -> None:
    linker = program.tmp_path / "bin" / "stubld"
    linker.write_text("#!/bin/sh\necho ld one\n", encoding="utf-8")
    linker.chmod(0o755)
    program.link(f"--ld-path={linker}")
    first = program.key()
    linker.write_text("#!/bin/sh\necho ld two\n", encoding="utf-8")

    program.link(f"--ld-path={linker}")

    assert program.key() != first
    assert program.links() == 2


def test_a_linker_that_cannot_run_is_a_failed_link(
    program: Program, capsys: pytest.CaptureFixture[str]
) -> None:
    missing = program.tmp_path / "nowhere" / "ld"

    assert program.link(f"--ld-path={missing}") == 127
    assert "cannot run" in capsys.readouterr().err


def test_a_failed_link_publishes_nothing_and_passes_the_status_on(
    program: Program, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("STUB_FAIL", "4")

    assert program.link() == 4

    assert not program.key_file.exists()
    assert not (program.store / "programs").exists()
    assert list((program.store / "stage").iterdir()) == []


def test_an_object_key_with_no_entry_is_a_usage_error(
    program: Program, capsys: pytest.CaptureFixture[str]
) -> None:
    program.units.append(program.work / "missing.key")

    assert program.link() == 2

    assert capsys.readouterr().err.startswith("store: ")


def test_a_key_file_whose_entry_is_gone_is_removed_so_make_builds_it_again(
    program: Program, capsys: pytest.CaptureFixture[str]
) -> None:
    stale = program.work / "gone.key"
    stale.write_text("0" * 64 + "\n", encoding="utf-8")
    program.units.append(stale)

    assert program.link() == 2

    assert not stale.exists()
    assert capsys.readouterr().err.endswith("removed it: run make again\n")


@pytest.mark.parametrize(
    "arguments",
    [
        ["link", "--exe", "e", "--", "cc"],
        ["link", "--program", "p.key", "--", "cc"],
        ["link", "--program", "p.key", "--exe", "e"],
        ["link", "--program", "p.key", "--exe", "e", "--"],
        ["link", "--program", "p", "--exe", "e", "--", "cc"],
    ],
)
def test_a_link_missing_a_part_is_a_usage_error(
    arguments: list[str], usage_error: Callable[[Sequence[str]], None]
) -> None:
    usage_error(arguments)


@pytest.mark.subprocess
def test_two_links_of_one_key_at_once_link_it_once(
    program: Program,
    run_twice: Callable[[Sequence[str]], tuple[int, int]],
) -> None:
    command = [sys.executable, "-m", "tools.store", "--store", str(program.store)]
    command += ["link", "--program", str(program.key_file), "--exe", str(program.exe)]
    command += ["--", str(program.compiler), *map(str, program.units)]

    assert run_twice(command) == (0, 0)

    assert program.links() == 1
    assert len(list((program.store / "programs").glob("*/*"))) == 1


def _read_key(key_file: Path) -> str:
    return key_file.read_text(encoding="utf-8").strip()


def _link_key(program: Program, *inputs: str | Path) -> programs.LinkKey:
    """Ask for the key of linking the units and inputs, by the units' keys."""
    command = [str(program.compiler), *map(str, program.units), *map(str, inputs)]
    object_keys = {unit: _read_key(unit) for unit in program.units}
    return programs.link_key(program.store, command, object_keys)


def test_link_key_is_the_key_the_link_writes(program: Program) -> None:
    program.link()
    written = program.key()

    assert _link_key(program).key == written


def test_link_key_takes_the_unit_keys_from_the_mapping_not_from_the_files(
    program: Program,
) -> None:
    program.link()
    written = program.key()
    object_keys = {unit: _read_key(unit) for unit in program.units}
    for unit in program.units:
        unit.unlink()
    command = [str(program.compiler), *map(str, program.units)]

    assert programs.link_key(program.store, command, object_keys).key == written


def test_link_key_is_the_key_of_a_link_with_libraries_and_a_library_key_file(
    program: Program,
) -> None:
    folder = program.tmp_path / "libs"
    folder.mkdir()
    (folder / "libx.so").write_text("one\n", encoding="utf-8")
    program.key_file = program.work / "libz.key"
    program.exe = program.work / "libz.a"
    program.link(archive=True)
    library_key = program.key()
    library = program.key_file
    program.key_file = program.work / "prog.key"
    program.exe = program.work / "prog"
    inputs = (f"-L{folder}", "-lx", library)
    program.link(*inputs)

    found = _link_key(program, *inputs)

    assert found.key == program.key()
    assert found.libraries == [library_key]


def test_link_key_of_an_object_the_store_lacks_is_an_error(program: Program) -> None:
    command = [str(program.compiler), "x.key"]

    with pytest.raises(StoreError):
        programs.link_key(program.store, command, {Path("x.key"): "0" * 64})
