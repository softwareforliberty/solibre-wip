"""The scope core: which programs a branch's changes reach.

Covers: mutation-scope R1, R2, R3, R4, R5
"""

from __future__ import annotations

from collections.abc import Mapping, Sequence

from tools.mutationscope import Change, ProgramInputs, Status, changed_programs

A, M, D = Status.ADDED, Status.MODIFIED, Status.DELETED

BUNDLES = ("org.solibre.init", "org.solibre.display", "org.solibre.files")
PATH = "tests/org.solibre.init/core/test_path.c"
PATH_SUBJECT = "src/org.solibre.init/core/path.c"
TIME = ProgramInputs(
    "core/test_time",
    "tests/org.solibre.init/core/test_time.c",
    (
        "tests/org.solibre.init/core/test_time.c",
        "src/org.solibre.init/core/time.c",
    ),
    ("src/org.solibre.init/core",),
)
PATHS = ProgramInputs(
    "core/test_path",
    PATH,
    (PATH, PATH_SUBJECT, "build/obj/gen/proto.c"),
    ("src/org.solibre.init/core", "build/obj/include"),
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
) -> list[str]:
    return changed_programs(
        [Change(status, path) for status, path in changes],
        programs,
        generated,
        decoded or {},
        BUNDLES,
        header_lists,
        every,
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
    shared = "src/org.solibre.init/core/shared.c"
    first = ProgramInputs("core/test_a", "t/a.c", ("t/a.c", shared), ())
    second = ProgramInputs("core/test_b", "t/b.c", ("t/b.c", shared), ())

    assert reached([(M, shared)], [second, first]) == ["core/test_b", "core/test_a"]
    assert reached([(M, shared)], [first, second]) == ["core/test_a", "core/test_b"]


def test_the_result_keeps_the_listing_order_not_the_order_of_the_changes() -> None:
    changes = [(M, PATH), (M, "src/org.solibre.init/core/time.c")]

    assert reached(changes) == ["core/test_time", "core/test_path"]


def test_a_change_to_nothing_a_program_has_takes_up_none() -> None:
    changes = [
        (M, "README.md"),
        (M, "tests/scripts/audit_notes.txt"),
        (M, "tools/store/trim.py"),
        (M, "scripts/audit"),
        (A, "docs/specs/mutation-scope/spec.md"),
    ]

    assert reached(changes) == []


def test_no_change_takes_up_no_program() -> None:
    assert reached([]) == []


def test_a_header_a_unit_of_the_program_included_takes_it_up() -> None:
    lists = {
        "core.objs/tests/org.solibre.init/core/test_path": [
            "src/org.solibre.init/core/path.h",
        ],
    }

    assert reached([(M, "src/org.solibre.init/core/path.h")], header_lists=lists) == [
        "core/test_path"
    ]


def test_a_header_of_another_program_takes_up_neither_this_one() -> None:
    lists = {
        "core.objs/tests/org.solibre.init/core/test_time": [
            "src/org.solibre.init/core/time.h",
        ],
        "core.objs/tests/org.solibre.init/core/test_path": [
            "src/org.solibre.init/core/path.h",
        ],
    }

    assert reached([(M, "src/org.solibre.init/core/time.h")], header_lists=lists) == [
        "core/test_time"
    ]


def test_a_unit_of_another_kind_does_not_join_the_program() -> None:
    lists = {"edge.objs/tests/org.solibre.init/core/test_path": ["x/y.h"]}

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
    assert reached([(M, "tests/org.solibre.init/core/data/sample.bin")]) == [
        "core/test_time",
        "core/test_path",
    ]


def test_a_data_file_of_a_bundle_a_program_compiles_a_source_of_takes_it_up() -> None:
    program = ProgramInputs(
        "display/test_x",
        "tests/org.solibre.display/test_x.c",
        ("tests/org.solibre.display/test_x.c", "src/org.solibre.init/core/time.c"),
        (),
    )

    assert reached([(M, "src/org.solibre.init/etc/table.txt")], [program]) == [
        "display/test_x"
    ]
    assert reached([(A, "tests/org.solibre.init/images/a.png")], [program]) == [
        "display/test_x"
    ]
    assert reached([(M, "src/org.solibre.files/etc/table.txt")], [program]) == []


def test_both_folders_of_a_bundle_a_program_compiles_a_test_source_of_are_data() -> (
    None
):
    only_tests = ProgramInputs(
        "files/test_f",
        "tests/org.solibre.files/test_f.c",
        ("tests/org.solibre.files/test_f.c",),
        (),
    )

    assert reached([(M, "tests/org.solibre.files/refs/a.png")], [only_tests]) == [
        "files/test_f"
    ]
    assert reached([(M, "src/org.solibre.files/etc/a.conf")], [only_tests]) == [
        "files/test_f"
    ]


def test_these_files_in_a_bundle_folder_are_not_data() -> None:
    for path in (
        "tests/org.solibre.init/core/other.c",
        "tests/org.solibre.init/core/other.cc",
        "src/org.solibre.init/core/other.cpp",
        "tests/org.solibre.init/core/other.h",
        "tests/org.solibre.init/core/other.hh",
        "tests/org.solibre.init/core/other.hpp",
        "tests/org.solibre.init/x.bats",
        "tests/org.solibre.init/x.py",
        "tests/org.solibre.init/README.md",
        "tests/org.solibre.init/docs/img.png",
        "src/org.solibre.init/docs/guide.txt",
    ):
        assert reached([(M, path)], header_lists={}) == [], path


def test_a_folder_under_tests_with_no_bundle_of_its_name_is_no_bundle_folder() -> None:
    program = ProgramInputs(
        "scripts/test_s", "tests/scripts/test_s.c", ("tests/scripts/test_s.c",), ()
    )

    assert reached([(M, "tests/scripts/data.bin")], [program]) == []


def test_a_deleted_source_or_header_in_a_source_folder_takes_up_the_program() -> None:
    assert reached([(D, "src/org.solibre.init/core/old.c")]) == [
        "core/test_time",
        "core/test_path",
    ]
    assert reached([(D, "src/org.solibre.init/core/old.h")], header_lists={}) == [
        "core/test_time",
        "core/test_path",
    ]


def test_a_deleted_header_in_an_include_folder_takes_up_the_program() -> None:
    assert reached([(D, "build/obj/include/old.h")], header_lists={}) == [
        "core/test_path"
    ]


def test_a_deletion_in_a_folder_of_no_source_of_its_own_takes_up_none() -> None:
    assert reached([(D, "src/org.solibre.files/old.c")], header_lists={}) == []
    assert reached([(M, "src/org.solibre.init/core/old.c")], header_lists={}) == []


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
        "tests/org.solibre.display/test_d.c",
        ("tests/org.solibre.display/test_d.c",),
        (),
    )
    decoded = {"tests/org.solibre.display/references/": ("tools/imagecmp/cmp.py",)}

    assert reached(
        [(M, "tools/imagecmp/cmp.py")], [TIME, program], decoded=decoded
    ) == ["display/test_d"]
    assert (
        reached([(M, "tools/imagecmp/other.py")], [TIME, program], decoded=decoded)
        == []
    )


def test_each_shared_input_takes_up_every_program() -> None:
    for path in (
        "Makefile",
        "mull.yml",
        "scripts/mull_score.py",
        "scripts/mutation-steps.sh",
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
