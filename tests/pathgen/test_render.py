from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

from tools.pathgen.render import render_header, render_make
from tools.pathgen.tree import PathEntry

FLAGS = ["-std=c17", "-Wall", "-Wextra", "-Werror", "-fsyntax-only"]
ENTRIES = [
    PathEntry("apps", "/apps", None),
    PathEntry("apps-f-img", "/apps/f.img", None),
    PathEntry("library-bundle", "/library/{bundle}", "/library/%s"),
    PathEntry(
        "library-bundle-abi-major",
        "/library/{bundle}/{abi-major}",
        "/library/%s/%s",
    ),
]


# Covers: filesystem-hierarchy R6
def test_header_begins_with_the_generated_comment_and_the_guard() -> None:
    lines = render_header(ENTRIES).splitlines()

    assert lines[:3] == [
        "/* Generated from config/paths.kdl. Do not edit. */",
        "#ifndef SOLIBRE_PATHS_H",
        "#define SOLIBRE_PATHS_H",
    ]
    assert lines[-1] == "#endif /* SOLIBRE_PATHS_H */"


# Covers: filesystem-hierarchy R6
def test_header_defines_the_root_then_one_macro_per_entry_in_order() -> None:
    defines = [
        line
        for line in render_header(ENTRIES).splitlines()
        if line.startswith("#define SOLIBRE_PATH_")
    ]

    assert defines == [
        '#define SOLIBRE_PATH_ROOT "/"',
        '#define SOLIBRE_PATH_APPS "/apps"',
        '#define SOLIBRE_PATH_APPS_F_IMG "/apps/f.img"',
        '#define SOLIBRE_PATH_LIBRARY_BUNDLE_FMT "/library/%s"',
        '#define SOLIBRE_PATH_LIBRARY_BUNDLE_ABI_MAJOR_FMT "/library/%s/%s"',
    ]


# Covers: filesystem-hierarchy R6
def test_header_ends_with_a_newline_and_has_no_trailing_blank_line() -> None:
    text = render_header(ENTRIES)

    assert text.endswith("#endif /* SOLIBRE_PATHS_H */\n")


# Covers: filesystem-hierarchy R6
def test_an_empty_tree_renders_only_the_root() -> None:
    defines = [
        line
        for line in render_header([]).splitlines()
        if line.startswith("#define SOLIBRE_PATH_")
    ]

    assert defines == ['#define SOLIBRE_PATH_ROOT "/"']
    assert render_make([]).splitlines()[-1:] == ["SOLIBRE_PATH_ROOT := /"]


# Covers: filesystem-hierarchy R6
def test_make_fragment_has_the_same_names_and_keeps_placeholders() -> None:
    lines = [
        line
        for line in render_make(ENTRIES).splitlines()
        if line.startswith("SOLIBRE_PATH_")
    ]

    assert lines == [
        "SOLIBRE_PATH_ROOT := /",
        "SOLIBRE_PATH_APPS := /apps",
        "SOLIBRE_PATH_APPS_F_IMG := /apps/f.img",
        "SOLIBRE_PATH_LIBRARY_BUNDLE_FMT := /library/{bundle}",
        "SOLIBRE_PATH_LIBRARY_BUNDLE_ABI_MAJOR_FMT := /library/{bundle}/{abi-major}",
    ]


# Covers: filesystem-hierarchy R6
def test_make_fragment_begins_with_the_generated_comment() -> None:
    text = render_make(ENTRIES)

    assert text.startswith("# Generated from config/paths.kdl. Do not edit.\n")
    assert text.endswith("\n")


# Covers: filesystem-hierarchy R6
def test_the_header_compiles_cleanly_with_the_native_gcc(
    tmp_path: Path,
) -> None:
    gcc = shutil.which("gcc")
    assert gcc is not None
    (tmp_path / "paths.h").write_text(render_header(ENTRIES), encoding="utf-8")
    source = tmp_path / "use.c"
    source.write_text(
        '#include "paths.h"\n'
        "#include <stdio.h>\n"
        "int main(void)\n"
        "{\n"
        "\tchar buf[64];\n"
        "\tsnprintf(buf, sizeof buf, SOLIBRE_PATH_LIBRARY_BUNDLE_FMT, "
        '"a");\n'
        "\tsnprintf(buf, sizeof buf, "
        'SOLIBRE_PATH_LIBRARY_BUNDLE_ABI_MAJOR_FMT, "a", "b");\n'
        "\treturn puts(SOLIBRE_PATH_ROOT SOLIBRE_PATH_APPS) < 0;\n"
        "}\n",
        encoding="utf-8",
    )

    result = subprocess.run(  # noqa: S603 - fixed arguments
        [gcc, *FLAGS, str(source)],
        capture_output=True,
        text=True,
        check=False,
    )

    assert result.returncode == 0, result.stderr
