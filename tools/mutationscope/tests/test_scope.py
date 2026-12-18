"""The scope core: which programs a branch's changes reach.

Covers: mutation-scope R1, R2, R3, R4, R5
Covers: mutation-scope-narrow R1, R4
"""

from __future__ import annotations

from collections.abc import Mapping, Sequence

from tools.mutationscope import (
    Change,
    Description,
    ProgramInputs,
    Status,
    changed_programs,
    differing,
)

A, M, D = Status.ADDED, Status.MODIFIED, Status.DELETED

BUNDLES = (
    "src/commands/org.solibre.init",
    "src/services/org.solibre.display",
    "src/applications/org.solibre.files",
)
PATH = "src/commands/org.solibre.init/tests/core/test_path.c"
PATH_SUBJECT = "src/commands/org.solibre.init/core/path.c"
TIME = ProgramInputs(
    "core/test_time",
    "src/commands/org.solibre.init/tests/core/test_time.c",
    (
        "src/commands/org.solibre.init/tests/core/test_time.c",
        "src/commands/org.solibre.init/core/time.c",
    ),
    ("src/commands/org.solibre.init/core",),
)
PATHS = ProgramInputs(
    "core/test_path",
    PATH,
    (PATH, PATH_SUBJECT, "build/obj/gen/proto.c"),
    ("src/commands/org.solibre.init/core", "build/obj/include"),
)
GENERATED = {
    "build/obj/include/solibre/paths.h": ("config/paths.kdl",),
    "build/obj/gen/proto.c": ("config/proto.kdl",),
}


def reached(
    changes: Sequence[tuple[Status, str]],
    programs: Sequence[ProgramInputs] = (TIME, PATHS),
    *,
    generated: Mapping[str, Sequence[str]] = GENERATED,
    decoded: Mapping[str, Sequence[str]] | None = None,
    header_lists: Mapping[str, Sequence[str]] | None = None,
    every: Sequence[str] = (),
    described: Sequence[str] = (),
    bundles: Sequence[str] = BUNDLES,
) -> list[str]:
    return changed_programs(
        [Change(status, path) for status, path in changes],
        programs,
        generated,
        decoded or {},
        bundles,
        header_lists,
        every,
        described,
    )


def test_a_modified_source_takes_up_its_program_alone() -> None:
    assert reached([(M, PATH)]) == ["core/test_path"]


def test_the_subject_a_program_mutates_takes_it_up() -> None:
    assert reached([(M, PATH_SUBJECT)]) == ["core/test_path"]


def test_an_added_or_deleted_source_takes_up_its_program() -> None:
    assert reached([(A, PATH)]) == ["core/test_path"]
    # A deleted source also reaches the programs with a source in its folder.
    assert reached([(D, PATH)]) == ["core/test_time", "core/test_path"]


def test_a_source_two_programs_compile_takes_up_both_in_the_listing_order() -> None:
    shared = "src/commands/org.solibre.init/core/shared.c"
    first = ProgramInputs("core/test_a", "t/a.c", ("t/a.c", shared), ())
    second = ProgramInputs("core/test_b", "t/b.c", ("t/b.c", shared), ())

    assert reached([(M, shared)], [second, first]) == ["core/test_b", "core/test_a"]
    assert reached([(M, shared)], [first, second]) == ["core/test_a", "core/test_b"]


def test_the_result_keeps_the_listing_order_not_the_order_of_the_changes() -> None:
    changes = [(M, PATH), (M, "src/commands/org.solibre.init/core/time.c")]

    assert reached(changes) == ["core/test_time", "core/test_path"]


def test_a_change_to_nothing_a_program_has_takes_up_none() -> None:
    changes = [
        (M, "README.md"),
        (M, "tests/scripts/audit_notes.txt"),
        (M, "tools/store/trim.py"),
        (M, "scripts/on-audit/audit.bash"),
        (A, "docs/specs/mutation-scope/spec.md"),
    ]

    assert reached(changes) == []


def test_no_change_takes_up_no_program() -> None:
    assert reached([]) == []


def test_a_header_a_unit_of_the_program_included_takes_it_up() -> None:
    lists = {
        "core.objs/src/commands/org.solibre.init/tests/core/test_path": [
            "src/commands/org.solibre.init/core/path.h",
        ],
    }

    assert reached(
        [(M, "src/commands/org.solibre.init/core/path.h")], header_lists=lists
    ) == ["core/test_path"]


def test_a_header_of_another_program_takes_up_neither_this_one() -> None:
    lists = {
        "core.objs/src/commands/org.solibre.init/tests/core/test_time": [
            "src/commands/org.solibre.init/core/time.h",
        ],
        "core.objs/src/commands/org.solibre.init/tests/core/test_path": [
            "src/commands/org.solibre.init/core/path.h",
        ],
    }

    assert reached(
        [(M, "src/commands/org.solibre.init/core/time.h")], header_lists=lists
    ) == ["core/test_time"]


def test_a_unit_of_another_kind_does_not_join_the_program() -> None:
    lists = {"edge.objs/src/commands/org.solibre.init/tests/core/test_path": ["x/y.h"]}

    assert reached([(M, "x/y.h")], header_lists=lists) == []


def test_a_header_list_joins_a_unit_of_a_cxx_source_by_its_stem() -> None:
    program = ProgramInputs("ui/test_x", "t/x.cc", ("t/x.cc", "s/y.cc"), ())
    lists = {"ui.objs/s/y": ["s/y.hh"]}

    assert reached([(M, "s/y.hh")], [program], header_lists=lists) == ["ui/test_x"]


def test_with_no_header_lists_every_changed_header_takes_up_every_program() -> None:
    for header in ("a/x.h", "a/x.hh", "a/x.hpp"):
        assert reached([(M, header)], header_lists=None) == [
            "core/test_time",
            "core/test_path",
        ]


def test_with_header_lists_an_unnamed_header_takes_up_none() -> None:
    assert reached([(M, "a/x.h")], header_lists={}) == []


def test_a_data_file_of_the_tests_bundle_folder_takes_up_the_program() -> None:
    assert reached(
        [(M, "src/commands/org.solibre.init/tests/core/data/sample.bin")]
    ) == [
        "core/test_time",
        "core/test_path",
    ]


def test_a_data_file_of_a_bundle_a_program_compiles_a_source_of_takes_it_up() -> None:
    program = ProgramInputs(
        "display/test_x",
        "src/services/org.solibre.display/tests/test_x.c",
        (
            "src/services/org.solibre.display/tests/test_x.c",
            "src/commands/org.solibre.init/core/time.c",
        ),
        (),
    )

    assert reached([(M, "src/commands/org.solibre.init/etc/table.txt")], [program]) == [
        "display/test_x"
    ]
    assert reached(
        [(A, "src/commands/org.solibre.init/tests/images/a.png")], [program]
    ) == ["display/test_x"]
    assert (
        reached([(M, "src/applications/org.solibre.files/etc/table.txt")], [program])
        == []
    )


def test_both_folders_of_a_bundle_a_program_compiles_a_test_source_of_are_data() -> (
    None
):
    only_tests = ProgramInputs(
        "files/test_f",
        "src/applications/org.solibre.files/tests/test_f.c",
        ("src/applications/org.solibre.files/tests/test_f.c",),
        (),
    )

    assert reached(
        [(M, "src/applications/org.solibre.files/tests/refs/a.png")], [only_tests]
    ) == ["files/test_f"]
    assert reached(
        [(M, "src/applications/org.solibre.files/etc/a.conf")], [only_tests]
    ) == ["files/test_f"]


def test_these_files_in_a_bundle_folder_are_not_data() -> None:
    for path in (
        "src/commands/org.solibre.init/tests/core/other.c",
        "src/commands/org.solibre.init/tests/core/other.cc",
        "src/commands/org.solibre.init/core/other.cpp",
        "src/commands/org.solibre.init/tests/core/other.h",
        "src/commands/org.solibre.init/tests/core/other.hh",
        "src/commands/org.solibre.init/tests/core/other.hpp",
        "src/commands/org.solibre.init/tests/x.bats",
        "src/commands/org.solibre.init/tests/x.py",
        "src/commands/org.solibre.init/tests/README.md",
        "src/commands/org.solibre.init/tests/docs/img.png",
        "src/commands/org.solibre.init/docs/guide.txt",
    ):
        assert reached([(M, path)], header_lists={}) == [], path


def test_a_bundle_folder_is_whatever_folder_the_bundles_are_given() -> None:
    program = ProgramInputs(
        "init/test_i",
        "src/commands/org.solibre.init/tests/test_i.c",
        ("src/commands/org.solibre.init/tests/test_i.c",),
        (),
    )

    assert reached(
        [(M, "src/commands/org.solibre.init/etc/a.conf")],
        [program],
        bundles=("src/commands/org.solibre.init",),
    ) == ["init/test_i"]
    assert (
        reached(
            [(M, "src/services/org.solibre.init/etc/a.conf")],
            [program],
            bundles=("src/commands/org.solibre.init",),
        )
        == []
    )


def test_a_folder_under_tests_with_no_bundle_of_its_name_is_no_bundle_folder() -> None:
    program = ProgramInputs(
        "scripts/test_s", "tests/scripts/test_s.c", ("tests/scripts/test_s.c",), ()
    )

    assert reached([(M, "tests/scripts/data.bin")], [program]) == []


def test_a_deleted_source_or_header_in_a_source_folder_takes_up_the_program() -> None:
    assert reached([(D, "src/commands/org.solibre.init/core/old.c")]) == [
        "core/test_time",
        "core/test_path",
    ]
    assert reached(
        [(D, "src/commands/org.solibre.init/core/old.h")], header_lists={}
    ) == [
        "core/test_time",
        "core/test_path",
    ]


def test_a_deleted_header_in_an_include_folder_takes_up_the_program() -> None:
    assert reached([(D, "build/obj/include/old.h")], header_lists={}) == [
        "core/test_path"
    ]


def test_a_deletion_in_a_folder_of_no_source_of_its_own_takes_up_none() -> None:
    assert (
        reached([(D, "src/applications/org.solibre.files/old.c")], header_lists={})
        == []
    )
    assert (
        reached([(M, "src/commands/org.solibre.init/core/old.c")], header_lists={})
        == []
    )


def test_a_change_to_a_generated_files_input_is_a_change_to_the_file() -> None:
    assert reached([(M, "config/proto.kdl")]) == ["core/test_path"]
    assert reached([(D, "config/proto.kdl")]) == ["core/test_path"]
    assert reached([(M, "config/other.kdl")]) == []


def test_a_change_to_a_generated_files_input_reaches_a_header_list_naming_it() -> None:
    program = ProgramInputs("ui/test_u", "t/u.c", ("t/u.c",), ())
    lists = {"ui.objs/t/u": ["build/obj/include/solibre/paths.h"]}

    assert reached([(M, "config/paths.kdl")], [TIME, program], header_lists=lists) == [
        "ui/test_u"
    ]


def test_a_change_to_a_decoded_folders_input_is_a_data_file_there() -> None:
    program = ProgramInputs(
        "display/test_d",
        "src/services/org.solibre.display/tests/test_d.c",
        ("src/services/org.solibre.display/tests/test_d.c",),
        (),
    )
    decoded = {
        "src/services/org.solibre.display/tests/references/": ("tools/imagecmp/cmp.py",)
    }

    assert reached(
        [(M, "tools/imagecmp/cmp.py")], [TIME, program], decoded=decoded
    ) == ["display/test_d"]
    assert (
        reached([(M, "tools/imagecmp/other.py")], [TIME, program], decoded=decoded)
        == []
    )


def test_each_shared_input_takes_up_every_program() -> None:
    for path in (
        "scripts/on-audit/mutation/describe-test-programs.mk",
        "mull.yml",
        "scripts/on-audit/mutation/score-mull-report.py",
        "scripts/on-audit/mutation/steps-and-settings.sh",
        "Dockerfile",
        "docker/step-sandbox/run.c",
        "vendor/org.gnu.bash/get.sh",
    ):
        for status in (A, M, D):
            assert reached([(status, path)]) == [
                "core/test_time",
                "core/test_path",
            ], path


def test_a_path_given_in_every_takes_up_every_program() -> None:
    changes = [(M, "lists/equivalent.txt")]

    assert reached(changes, every=("lists/equivalent.txt",)) == [
        "core/test_time",
        "core/test_path",
    ]
    assert reached(changes) == []


def test_names_beside_the_shared_inputs_do_not_take_up_every_program() -> None:
    for path in ("Makefile.bak", "dockerfile", "docker", "vendors/x", "mull.yml.orig"):
        assert reached([(M, path)]) == [], path


def test_a_makefile_change_alone_takes_up_no_program() -> None:
    for status in (A, M, D):
        assert reached([(status, "Makefile")]) == []


def test_the_described_programs_are_changed_in_the_listing_order() -> None:
    assert reached([], described=["core/test_path"]) == ["core/test_path"]
    assert reached([], described=["core/test_path", "core/test_time"]) == [
        "core/test_time",
        "core/test_path",
    ]
    assert reached([(M, "Makefile")], described=["core/test_time"]) == [
        "core/test_time"
    ]


def test_the_described_programs_join_those_a_change_reaches() -> None:
    assert reached([(M, PATH)], described=["core/test_time"]) == [
        "core/test_time",
        "core/test_path",
    ]


def test_a_described_name_that_is_no_program_is_ignored() -> None:
    assert reached([], described=["core/test_none"]) == []


def described_with(*lines: str) -> Description:
    return tuple(lines)


OWN = described_with("own core/test_path cc -c", "needs core/test_path gen/paths.h")


def test_equal_descriptions_differ_in_no_program() -> None:
    assert differing({"core/test_path": OWN}, {"core/test_path": OWN}) == frozenset()


def test_a_changed_own_line_makes_the_program_differ() -> None:
    new = described_with("own core/test_path cc -O2 -c", OWN[1])

    assert differing({"core/test_path": OWN}, {"core/test_path": new}) == {
        "core/test_path"
    }


def test_a_changed_made_line_of_a_needed_target_makes_the_program_differ() -> None:
    old = (*OWN, "made gen/paths.h write a")
    new = (*OWN, "made gen/paths.h write b")

    assert differing({"core/test_path": old}, {"core/test_path": new}) == {
        "core/test_path"
    }


def test_only_a_changed_wrote_digest_of_a_needed_target_makes_it_differ() -> None:
    old = (*OWN, "made gen/paths.h write a", "wrote gen/paths.h /x aa")
    new = (*OWN, "made gen/paths.h write a", "wrote gen/paths.h /x bb")

    assert differing({"core/test_path": old}, {"core/test_path": new}) == {
        "core/test_path"
    }


def test_a_target_only_another_program_needs_does_not_make_this_one_differ() -> None:
    other_old = ("own core/test_time cc", "needs core/test_time gen/other.h")
    other_new = (*other_old, "made gen/other.h write b")
    base = {"core/test_path": OWN, "core/test_time": other_old}
    branch = {"core/test_path": OWN, "core/test_time": other_new}

    assert differing(base, branch) == {"core/test_time"}


def test_a_program_new_at_the_branch_differs() -> None:
    assert differing({}, {"core/test_path": OWN}) == {"core/test_path"}


def test_a_program_only_the_base_describes_is_no_changed_program() -> None:
    assert differing({"core/test_path": OWN}, {}) == frozenset()
