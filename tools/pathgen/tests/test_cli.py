from __future__ import annotations

import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path

import pytest

from tools.pathgen import __main__ as cli
from tools.pathgen import render
from tools.pathgen.tree import PathEntry

ROOT = Path(__file__).resolve().parents[3]
GOOD = 'dir "apps" id="apps" {\n  file "f.img" id="apps-f-img"\n}\n'


def run(source: Path, tmp_path: Path) -> int:
    return cli.main(
        [str(source), str(tmp_path / "paths.h"), str(tmp_path / "paths.mk")]
    )


def write_input(tmp_path: Path, text: str) -> Path:
    source = tmp_path / "paths.kdl"
    source.write_text(text, encoding="utf-8")
    return source


# Covers: filesystem-hierarchy R6
def test_it_writes_both_outputs_and_exits_zero(tmp_path: Path) -> None:
    source = write_input(tmp_path, GOOD)

    assert run(source, tmp_path) == 0

    header = (tmp_path / "paths.h").read_text(encoding="utf-8")
    fragment = (tmp_path / "paths.mk").read_text(encoding="utf-8")
    assert '#define SOLIBRE_PATH_APPS_F_IMG "/apps/f.img"' in header
    assert "SOLIBRE_PATH_APPS_F_IMG := /apps/f.img" in fragment


# Covers: filesystem-hierarchy R6
def test_it_replaces_existing_outputs_and_leaves_no_temporary_file(
    tmp_path: Path,
) -> None:
    (tmp_path / "paths.h").write_text("old", encoding="utf-8")
    (tmp_path / "paths.mk").write_text("old", encoding="utf-8")
    source = write_input(tmp_path, GOOD)

    assert run(source, tmp_path) == 0

    assert (tmp_path / "paths.h").read_text(encoding="utf-8") != "old"
    assert (tmp_path / "paths.mk").read_text(encoding="utf-8") != "old"
    assert sorted(path.name for path in tmp_path.iterdir()) == [
        "paths.h",
        "paths.kdl",
        "paths.mk",
    ]


# Covers: filesystem-hierarchy R7
def test_a_broken_rule_prints_the_message_and_changes_nothing(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    (tmp_path / "paths.h").write_text("old header", encoding="utf-8")
    (tmp_path / "paths.mk").write_text("old fragment", encoding="utf-8")
    source = write_input(tmp_path, 'dir "etc" id="etc"\n')

    assert run(source, tmp_path) == 1

    assert capsys.readouterr().err == (
        f"{source}: /etc: legacy directory not allowed\n"
    )
    assert (tmp_path / "paths.h").read_text(encoding="utf-8") == "old header"
    assert (tmp_path / "paths.mk").read_text(encoding="utf-8") == "old fragment"


# Covers: filesystem-hierarchy R7
def test_a_broken_rule_creates_no_output(tmp_path: Path) -> None:
    source = write_input(tmp_path, 'dir "etc" id="etc"\n')

    assert run(source, tmp_path) == 1

    assert sorted(path.name for path in tmp_path.iterdir()) == ["paths.kdl"]


# Covers: filesystem-hierarchy R7
def test_invalid_kdl_prints_the_parsers_message(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    (tmp_path / "paths.h").write_text("old", encoding="utf-8")
    source = write_input(tmp_path, "a=")

    assert run(source, tmp_path) == 1

    error = capsys.readouterr().err
    assert error.startswith(f"{source}: ")
    assert error.count("\n") == 1
    assert (tmp_path / "paths.h").read_text(encoding="utf-8") == "old"
    assert not (tmp_path / "paths.mk").exists()


# Covers: filesystem-hierarchy R7, test-scaffolding R13
def test_neither_output_is_written_until_both_are_rendered(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    header = tmp_path / "paths.h"
    fragment = tmp_path / "paths.mk"
    header.write_text("old header", encoding="utf-8")
    fragment.write_text("old fragment", encoding="utf-8")
    real_render_make = render.render_make
    seen: list[tuple[str, str]] = []

    def spy(entries: Sequence[PathEntry]) -> str:
        seen.append(
            (
                header.read_text(encoding="utf-8"),
                fragment.read_text(encoding="utf-8"),
            )
        )
        return real_render_make(entries)

    monkeypatch.setattr(render, "render_make", spy)
    source = write_input(tmp_path, GOOD)

    assert run(source, tmp_path) == 0

    assert seen == [("old header", "old fragment")]
    assert header.read_text(encoding="utf-8") != "old header"
    assert fragment.read_text(encoding="utf-8") != "old fragment"


# Covers: filesystem-hierarchy R6
def test_the_wrong_number_of_arguments_prints_usage(
    capsys: pytest.CaptureFixture[str],
) -> None:
    assert cli.main(["only-one"]) == 2

    assert capsys.readouterr().err.startswith("usage: ")


# Covers: filesystem-hierarchy R6, R7
@pytest.mark.subprocess
def test_it_runs_as_python_dash_m_tools_pathgen(tmp_path: Path) -> None:
    source = write_input(tmp_path, GOOD)

    result = subprocess.run(  # noqa: S603 - fixed arguments
        [
            *(sys.executable, "-m", "tools.pathgen", str(source)),
            *(str(tmp_path / "paths.h"), str(tmp_path / "paths.mk")),
        ],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    )

    assert result.returncode == 0, result.stderr
    assert (tmp_path / "paths.mk").exists()
