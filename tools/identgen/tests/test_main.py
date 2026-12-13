from __future__ import annotations

import subprocess
import sys
from pathlib import Path

import pytest

from tools.identgen import __main__ as cli

ROOT = Path(__file__).resolve().parents[3]
GOOD = 'identity "a" uid=100 gid=100\n'


def run(text: str, tmp_path: Path) -> int:
    source = tmp_path / "identities.kdl"
    source.write_text(text, encoding="utf-8")
    return cli.main([str(source), str(tmp_path / "identities.h")])


# Covers: process-identities R2
def test_it_writes_the_header_and_exits_zero(tmp_path: Path) -> None:
    assert run(GOOD, tmp_path) == 0

    text = (tmp_path / "identities.h").read_text(encoding="utf-8")
    assert "#define SOLIBRE_IDENTITY_A_UID 100\n" in text
    assert "#define SOLIBRE_IDENTITY_A_GID 100\n" in text


# Covers: process-identities R2
def test_the_header_names_the_input_path_it_was_given(tmp_path: Path) -> None:
    run(GOOD, tmp_path)

    first_line = (tmp_path / "identities.h").read_text(encoding="utf-8")
    assert first_line.startswith(
        f"/* Generated from {tmp_path / 'identities.kdl'}. Do not edit. */\n"
    )


# Covers: process-identities R3
def test_a_broken_file_prints_the_line_and_writes_nothing(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    status = run('identity "a" uid=1 gid=100\n', tmp_path)

    assert status == 1
    assert capsys.readouterr().err == (
        f"{tmp_path / 'identities.kdl'}: a: uid out of range\n"
    )
    assert not (tmp_path / "identities.h").exists()


# Covers: process-identities R3
def test_a_broken_file_leaves_an_existing_header_as_it_was(tmp_path: Path) -> None:
    (tmp_path / "identities.h").write_text("old", encoding="utf-8")

    assert run('identity "a" uid=1 gid=100\n', tmp_path) == 1

    assert (tmp_path / "identities.h").read_text(encoding="utf-8") == "old"


# Covers: process-identities R3
def test_invalid_kdl_prints_the_parsers_message(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    status = run("a=", tmp_path)

    error = capsys.readouterr().err
    assert status == 1
    assert error.startswith(f"{tmp_path / 'identities.kdl'}: ")
    assert error.count("\n") == 1
    assert not (tmp_path / "identities.h").exists()


# Covers: process-identities R3
def test_a_file_that_is_not_utf8_prints_one_error_line(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    source = tmp_path / "identities.kdl"
    source.write_bytes(b"display uid=1 gid=1 \xff\n")
    header = tmp_path / "identities.h"

    status = cli.main([str(source), str(header)])

    error = capsys.readouterr().err
    assert status == 1
    assert error.startswith(f"{source}: ")
    assert error.count("\n") == 1
    assert not header.exists()


def test_the_wrong_number_of_arguments_prints_usage(
    capsys: pytest.CaptureFixture[str],
) -> None:
    assert cli.main(["only-one"]) == 2
    assert capsys.readouterr().err == "usage: identgen <input> <header>\n"


# Covers: process-identities R2
@pytest.mark.subprocess
def test_it_runs_as_python_dash_m_tools_identgen(tmp_path: Path) -> None:
    source = tmp_path / "identities.kdl"
    source.write_text(GOOD, encoding="utf-8")

    result = subprocess.run(  # noqa: S603 - fixed arguments
        [
            *(sys.executable, "-m", "tools.identgen", str(source)),
            str(tmp_path / "identities.h"),
        ],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    )

    assert result.returncode == 0, result.stderr
    assert (tmp_path / "identities.h").exists()
