from __future__ import annotations

import errno
import subprocess
import sys
from pathlib import Path

import pytest

from tools.protogen import __main__ as cli

ROOT = Path(__file__).resolve().parents[3]
GOOD = (
    'interface "my-iface" version=1 max-size=64 {\n side "a"\n side "b"\n'
    ' message "m" id=1 from="a" {\n  field "n" "u8"\n }\n}\n'
)
USAGE = "usage: python -m tools.protogen <schema> <output folder>\n"


def write(tmp_path: Path, text: str) -> Path:
    source = tmp_path / "s.kdl"
    source.write_text(text, encoding="utf-8")
    return source


def names(folder: Path) -> list[str]:
    return sorted(path.name for path in folder.iterdir())


# Covers: scene-workers R2
def test_it_writes_both_files_named_after_the_interface(tmp_path: Path) -> None:
    out = tmp_path / "out"

    assert cli.main([str(write(tmp_path, GOOD)), str(out)]) == 0

    assert names(out) == ["my_iface.cc", "my_iface.h"]
    header = (out / "my_iface.h").read_text(encoding="utf-8")
    assert "namespace solibre::display::protocol::my_iface" in header


# Covers: scene-workers R2
def test_an_unchanged_output_is_not_rewritten(tmp_path: Path) -> None:
    out = tmp_path / "out"
    source = write(tmp_path, GOOD)
    cli.main([str(source), str(out)])
    stale = out / "my_iface.h"
    stale.write_text("stale", encoding="utf-8")
    kept = out / "my_iface.cc"
    before = kept.stat().st_mtime_ns

    assert cli.main([str(source), str(out)]) == 0

    assert stale.read_text(encoding="utf-8").startswith("// Generated")
    assert kept.stat().st_mtime_ns == before
    assert names(out) == ["my_iface.cc", "my_iface.h"]


# Covers: scene-workers R2
def test_a_second_run_changes_no_file(tmp_path: Path) -> None:
    out = tmp_path / "out"
    source = write(tmp_path, GOOD)
    cli.main([str(source), str(out)])
    before = {p.name: p.stat().st_mtime_ns for p in out.iterdir()}

    cli.main([str(source), str(out)])

    assert {p.name: p.stat().st_mtime_ns for p in out.iterdir()} == before


# Covers: scene-workers R3
def test_a_broken_rule_prints_the_place_and_leaves_the_outputs(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    out = tmp_path / "out"
    out.mkdir()
    (out / "my_iface.h").write_text("old", encoding="utf-8")
    source = write(tmp_path, GOOD.replace('from="a"', 'from="z"'))

    assert cli.main([str(source), str(out)]) == 1

    assert capsys.readouterr().err == f"{source}: m: unknown side\n"
    assert names(out) == ["my_iface.h"]
    assert (out / "my_iface.h").read_text(encoding="utf-8") == "old"


# Covers: scene-workers R3
def test_a_missing_schema_prints_the_strerror(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    source = tmp_path / "none.kdl"

    assert cli.main([str(source), str(tmp_path / "out")]) == 1

    assert capsys.readouterr().err == f"{source}: No such file or directory\n"
    assert not (tmp_path / "out").exists()


def assert_one_line_error_for(
    source: Path, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    """Run the generator on a source that fails: one line naming it, no output."""
    assert cli.main([str(source), str(tmp_path / "out")]) == 1

    error = capsys.readouterr().err
    assert error.startswith(f"{source}: ")
    assert error.count("\n") == 1
    assert not (tmp_path / "out").exists()


# Covers: scene-workers R3
def test_a_schema_that_is_not_text_prints_the_decoders_message(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    source = tmp_path / "s.kdl"
    source.write_bytes(b"\xff\xfe")

    assert_one_line_error_for(source, tmp_path, capsys)


# Covers: scene-workers R3
def test_invalid_kdl_prints_the_parsers_message(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    source = write(tmp_path, "a=")

    assert_one_line_error_for(source, tmp_path, capsys)


# Covers: scene-workers R3
def test_an_output_folder_that_cannot_be_made_prints_its_strerror(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    folder = tmp_path / "file"
    folder.write_text("x", encoding="utf-8")

    assert cli.main([str(write(tmp_path, GOOD)), str(folder)]) == 1

    assert capsys.readouterr().err == f"{folder}: File exists\n"


# Covers: scene-workers R2, R3
def test_a_file_that_cannot_be_written_leaves_every_output_as_it_was(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    out = tmp_path / "out"
    out.mkdir()
    (out / "my_iface.h").write_text("old", encoding="utf-8")
    (out / "my_iface.cc").write_text("old", encoding="utf-8")
    (out / "my_iface.cc.new").mkdir()

    assert cli.main([str(write(tmp_path, GOOD)), str(out)]) == 1

    assert capsys.readouterr().err == f"{out}: Is a directory\n"
    assert (out / "my_iface.h").read_text(encoding="utf-8") == "old"
    assert (out / "my_iface.cc").read_text(encoding="utf-8") == "old"
    assert names(out) == ["my_iface.cc", "my_iface.cc.new", "my_iface.h"]


# Covers: scene-workers R2, R3
def test_a_write_that_fails_partway_leaves_no_new_file_behind(
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    out = tmp_path / "out"

    def full_disk(self: Path, data: bytes) -> int:
        with self.open("wb") as handle:
            handle.write(data[:3])
        raise OSError(errno.ENOSPC, "No space left on device")

    monkeypatch.setattr(Path, "write_bytes", full_disk)

    assert cli.main([str(write(tmp_path, GOOD)), str(out)]) == 1

    assert capsys.readouterr().err == f"{out}: No space left on device\n"
    assert names(out) == []


# Covers: scene-workers R3
@pytest.mark.parametrize("argv", [[], ["one"], ["a", "b", "c"]])
def test_other_arguments_print_usage(
    argv: list[str], capsys: pytest.CaptureFixture[str]
) -> None:
    assert cli.main(argv) == 2

    assert capsys.readouterr().err == USAGE


# Covers: scene-workers R2, R3
@pytest.mark.subprocess
def test_it_runs_as_python_dash_m_tools_protogen(tmp_path: Path) -> None:
    source = write(tmp_path, GOOD)

    result = subprocess.run(  # noqa: S603 - fixed arguments
        [sys.executable, "-m", "tools.protogen", str(source), str(tmp_path / "o")],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    )

    assert result.returncode == 0
    assert (tmp_path / "o" / "my_iface.cc").exists()
