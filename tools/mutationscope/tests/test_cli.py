"""The scope tool's command line.

Covers: mutation-scope R2, R3
Covers: mutation-scope-narrow R1, R2, R3
"""

from __future__ import annotations

import io
from pathlib import Path

import pytest

from tools.mutationscope.cli import run

TEST_C = "src/commands/org.solibre.init/tests/core/test_path.c"
SUBJECT_C = "src/commands/org.solibre.init/core/path.c"
GOAL = f"""\
program core/test_path {TEST_C}
source core/test_path {TEST_C}
source core/test_path {SUBJECT_C}
include core/test_path src/commands/org.solibre.init/core
program core/test_time src/commands/org.solibre.init/tests/core/test_time.c
source core/test_time src/commands/org.solibre.init/tests/core/test_time.c
"""


class Setup:
    """A checkout, a goal file and a gate folder in a temporary folder."""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.inputs = root / "inputs.txt"
        self.gate = root / "gate"
        self.kind_map("commands/org.solibre.init")

    def kind_map(self, *lines: str) -> None:
        """Write the checkout's kind map, a `<kind>/<id>` line for each folder."""
        path = self.root / "config" / "kind-map.txt"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("".join(f"{line}\n" for line in lines), encoding="utf-8")

    def goal(self, text: str = GOAL) -> None:
        self.inputs.write_text(text, encoding="utf-8")

    def header_list(self, unit: str, text: str) -> None:
        path = self.gate / f"{unit}.d"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def descriptions(self, base: str, branch: str) -> list[str]:
        """Write the two description files and return the option's words."""
        base_file, branch_file = self.root / "base.desc", self.root / "branch.desc"
        base_file.write_text(base, encoding="utf-8")
        branch_file.write_text(branch, encoding="utf-8")
        return ["--descriptions", str(base_file), str(branch_file)]

    def run(
        self,
        changes: bytes,
        *extra: str,
        obj: str = "/scratch",
    ) -> int:
        argv = [
            "--inputs",
            str(self.inputs),
            "--obj",
            obj,
            "--header-lists",
            str(self.gate),
            "--root",
            str(self.root),
            *extra,
        ]
        return run(argv, io.BytesIO(changes))


@pytest.fixture
def setup(tmp_path: Path) -> Setup:
    made = Setup(tmp_path)
    made.goal()
    return made


def out(capsys: pytest.CaptureFixture[str]) -> list[str]:
    return capsys.readouterr().out.splitlines()


def test_no_arguments_print_the_usage_and_exit_2(
    capsys: pytest.CaptureFixture[str],
) -> None:
    assert run([], io.BytesIO(b"")) == 2
    assert "usage:" in capsys.readouterr().err


def test_an_unknown_option_exits_2(capsys: pytest.CaptureFixture[str]) -> None:
    assert run(["--nope"], io.BytesIO(b"")) == 2
    assert "usage:" in capsys.readouterr().err


def test_a_changed_source_prints_its_program(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.run(f"M\0{SUBJECT_C}\0".encode()) == 0
    assert out(capsys) == ["core/test_path"]


def test_no_change_prints_nothing(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.run(b"") == 0
    assert capsys.readouterr().out == ""


def test_the_pairs_hold_each_status_and_a_path_with_spaces(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    data = "src/commands/org.solibre.init/tests/my data.bin"
    changes = f"A\0x.txt\0D\0{SUBJECT_C}\0M\0{data}\0"

    assert setup.run(changes.encode()) == 0
    assert out(capsys) == ["core/test_path", "core/test_time"]
    assert setup.run(b"A\0src/commands/org.solibre.init/tests/my data.bin\0") == 0
    assert out(capsys) == ["core/test_path", "core/test_time"]
    assert setup.run(b"A\0src/commands/org.solibre.init/tests/my\0") == 0
    assert out(capsys) == ["core/test_path", "core/test_time"]


def test_the_programs_print_in_the_goals_order(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    changes = f"M\0src/commands/org.solibre.init/tests/core/test_time.c\0M\0{TEST_C}\0"

    assert setup.run(changes.encode()) == 0
    assert out(capsys) == ["core/test_path", "core/test_time"]


def test_the_scratch_prefix_becomes_the_build_tree(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    setup.goal(
        GOAL
        + "source core/test_path /scratch/gen/proto.c\n"
        + "generated /scratch/gen/proto.c config/proto.kdl\n"
        + "decoded src/services/org.solibre.display/tests/references/ "
        + "tools/imagecmp/cmp.py\n"
    )

    assert setup.run(b"M\0config/proto.kdl\0") == 0
    assert out(capsys) == ["core/test_path"]
    assert setup.run(b"M\0build/obj/gen/proto.c\0") == 0
    assert out(capsys) == ["core/test_path"]


def test_a_decoded_folders_input_takes_up_the_programs_of_its_bundle(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    setup.kind_map("commands/org.solibre.init", "services/org.solibre.display")
    setup.goal(
        "program d/t src/services/org.solibre.display/tests/t.c\n"
        "source d/t src/services/org.solibre.display/tests/t.c\n"
        "decoded src/services/org.solibre.display/tests/references/ "
        "tools/imagecmp/cmp.py\n"
    )

    assert setup.run(b"M\0tools/imagecmp/cmp.py\0") == 0
    assert out(capsys) == ["d/t"]


def test_the_bundles_are_the_kind_maps_folders(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.run(b"M\0src/commands/org.solibre.init/tests/core/data.bin\0") == 0
    assert out(capsys) == ["core/test_path", "core/test_time"]
    assert setup.run(b"M\0tests/other/data.bin\0") == 0
    assert capsys.readouterr().out == ""


@pytest.mark.parametrize(
    "line", ["org.solibre.display", "services/", "/org.x", "a/b/c"]
)
def test_a_malformed_line_in_the_kind_map_is_an_input_error(
    setup: Setup, capsys: pytest.CaptureFixture[str], line: str
) -> None:
    setup.kind_map("commands/org.solibre.init", line)

    assert setup.run(b"M\0src/commands/org.solibre.init/tests/core/data.bin\0") == 2
    captured = capsys.readouterr()
    assert captured.out == ""
    assert f"malformed line in the kind map: {line}" in captured.err


def test_a_checkout_without_a_kind_map_is_an_input_error(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    (setup.root / "config" / "kind-map.txt").unlink()

    assert setup.run(b"M\0src/commands/org.solibre.init/tests/core/data.bin\0") == 2
    assert "cannot read" in capsys.readouterr().err


def test_each_every_option_takes_up_every_program(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    changes = b"M\0lists/equivalent.txt\0"

    assert setup.run(changes, "--every", "lists/other.txt") == 0
    assert capsys.readouterr().out == ""
    assert (
        setup.run(
            changes, "--every", "lists/other.txt", "--every", "./lists/equivalent.txt"
        )
        == 0
    )
    assert out(capsys) == ["core/test_path", "core/test_time"]


def test_the_shared_inputs_take_up_every_program(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.run(b"M\0mull.yml\0") == 0
    assert out(capsys) == ["core/test_path", "core/test_time"]


DESC = (
    "program core/test_path\nown core/test_path cc\n"
    "program core/test_time\nown core/test_time cc\n"
)
CHANGED = DESC.replace("own core/test_time cc", "own core/test_time cc -O2")
COULD_NOT = (
    "# could not compare the programs' build descriptions: every program taken up"
)


def test_a_makefile_change_takes_up_the_programs_whose_description_differs(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    option = setup.descriptions(DESC, CHANGED)

    assert setup.run(b"M\0Makefile\0", *option) == 0
    assert out(capsys) == [
        "core/test_time",
        "# the Makefile's change reaches 1 of 2 programs",
    ]


def test_a_makefile_change_that_alters_no_description_takes_up_none(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    option = setup.descriptions(DESC, DESC)

    assert setup.run(b"M\0Makefile\0", *option) == 0
    assert out(capsys) == ["# the Makefile's change reaches 0 of 2 programs"]


def test_the_makefile_changes_programs_join_the_other_changes_programs(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    option = setup.descriptions(DESC, CHANGED)

    assert setup.run(f"M\0Makefile\0M\0{SUBJECT_C}\0".encode(), *option) == 0
    assert out(capsys) == [
        "core/test_path",
        "core/test_time",
        "# the Makefile's change reaches 1 of 2 programs",
    ]


def test_a_makefile_change_with_no_descriptions_takes_up_every_program(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert setup.run(b"M\0Makefile\0") == 0
    assert out(capsys) == ["core/test_path", "core/test_time", COULD_NOT]


@pytest.mark.parametrize("status", ["A", "D"])
def test_an_added_or_deleted_makefile_takes_up_every_program(
    setup: Setup, capsys: pytest.CaptureFixture[str], status: str
) -> None:
    option = setup.descriptions(DESC, DESC)

    assert setup.run(f"{status}\0Makefile\0".encode(), *option) == 0
    assert out(capsys) == ["core/test_path", "core/test_time", COULD_NOT]


def test_no_makefile_change_prints_no_scope_line_and_reads_no_description(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    option = setup.descriptions(DESC, CHANGED)

    assert setup.run(f"M\0{SUBJECT_C}\0".encode(), *option) == 0
    assert out(capsys) == ["core/test_path"]
    assert setup.run(b"", *option) == 0
    assert capsys.readouterr().out == ""


def test_a_malformed_description_exits_2_with_a_message(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    option = setup.descriptions(DESC, DESC + "own core/test_path\n")

    assert setup.run(b"M\0Makefile\0", *option) == 2
    captured = capsys.readouterr()
    assert captured.out == ""
    assert "own core/test_path" in captured.err


def test_a_missing_description_file_exits_2_with_a_message(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    option = setup.descriptions(DESC, DESC)
    (setup.root / "base.desc").unlink()

    assert setup.run(b"M\0Makefile\0", *option) == 2
    assert "base.desc" in capsys.readouterr().err


def test_a_header_list_takes_up_the_programs_whose_units_included_the_header(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    root = setup.root
    setup.header_list(
        f"core.objs/{TEST_C.removesuffix('.c')}",
        f"build/obj/core.objs/x.o: {TEST_C} \\\n"
        f"  {root}/src/commands/org.solibre.init/core/path.h \\\n"
        "  src/commands/org.solibre.init/core/common.h\n",
    )
    setup.header_list(
        "core.objs/src/commands/org.solibre.init/tests/core/test_time",
        "x.o: src/commands/org.solibre.init/tests/core/test_time.c\n",
    )

    for header in (
        "src/commands/org.solibre.init/core/path.h",
        "src/commands/org.solibre.init/core/common.h",
    ):
        assert setup.run(f"M\0{header}\0".encode()) == 0
        assert out(capsys) == ["core/test_path"]
    assert setup.run(b"M\0src/commands/org.solibre.init/core/other.h\0") == 0
    assert capsys.readouterr().out == ""


def test_an_entry_list_is_not_a_header_list(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    setup.header_list(
        "core.objs/src/commands/org.solibre.init/tests/core/test_path",
        "x.o: src/commands/org.solibre.init/tests/core/test_path.c\n",
    )
    setup.header_list(
        "core.objs/src/commands/org.solibre.init/tests/core/test_time.entry",
        "x: a/b.h\n",
    )

    assert setup.run(b"M\0a/b.h\0") == 0
    assert capsys.readouterr().out == ""


def test_a_missing_header_lists_folder_takes_every_changed_header_up(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    assert not setup.gate.exists()

    assert setup.run(b"M\0any/where.h\0") == 0
    assert out(capsys) == ["core/test_path", "core/test_time"]


def test_a_folder_with_no_header_list_is_no_header_lists(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    setup.gate.mkdir()

    assert setup.run(b"M\0any/where.hh\0") == 0
    assert out(capsys) == ["core/test_path", "core/test_time"]


def test_a_missing_inputs_file_exits_2_with_a_message(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    setup.inputs.unlink()

    assert setup.run(b"") == 2
    captured = capsys.readouterr()
    assert captured.out == ""
    assert str(setup.inputs) in captured.err


@pytest.mark.parametrize(
    "line",
    [
        "program only-a-name",
        "source core/test_path",
        "include a",
        "generated one",
        "decoded one",
        "unknown a b",
        "program a b c",
    ],
)
def test_a_malformed_goal_line_exits_2_with_a_message(
    setup: Setup, capsys: pytest.CaptureFixture[str], line: str
) -> None:
    setup.goal(GOAL + line + "\n")

    assert setup.run(b"") == 2
    captured = capsys.readouterr()
    assert captured.out == ""
    assert line in captured.err


def test_a_source_of_no_program_exits_2(
    setup: Setup, capsys: pytest.CaptureFixture[str]
) -> None:
    setup.goal(GOAL + "source nobody a.c\n")

    assert setup.run(b"") == 2
    assert "nobody" in capsys.readouterr().err


@pytest.mark.parametrize(
    "changes",
    [b"X\0a.c\0", b"M\0", b"M\0a.c\0D\0", b"MM\0a.c\0", b"M"],
)
def test_a_malformed_change_exits_2_with_a_message(
    setup: Setup, capsys: pytest.CaptureFixture[str], changes: bytes
) -> None:
    assert setup.run(changes) == 2
    captured = capsys.readouterr()
    assert captured.out == ""
    assert captured.err.startswith("mutationscope: ")
