"""The make edge, over a fake `make` that stands in for the Makefile."""

from __future__ import annotations

import os
from pathlib import Path

import pytest

from tools.fuzzcheck import make
from tools.fuzzcheck.check import Harness

# The fake answers the listing goal with the file FAKE_LISTING holds, and the
# build goal by writing each name of FAKE_BUILT to the file after FUZZ_BUILT=,
# then exiting with FAKE_STATUS, as `make -k` does when a harness fails.
_FAKE_MAKE = """#!/bin/sh
echo "$@" >>"$FAKE_CALLS"
for arg in "$@"; do
  case "$arg" in
    FUZZ_BUILT=*) built="${arg#FUZZ_BUILT=}" ;;
    _print-fuzz-harnesses) cat "$FAKE_LISTING" || exit 2; exit 0 ;;
  esac
done
[ -z "$built" ] || printf '%s\\n' $FAKE_BUILT >"$built"
echo "make: output of the build"
exit "${FAKE_STATUS:-0}"
"""

_LISTING = (
    "fuzz_a build/obj/fuzz/fuzz_a build/obj/stamps/fuzz-fuzz_a.key "
    "tests/x/fuzz/corpus/fuzz_a build/obj/fuzz/fuzz_a.objs/a.d "
    "build/obj/fuzz/fuzz_a.objs/b.d\n"
    "fuzz_b build/obj/fuzz/fuzz_b build/obj/stamps/fuzz-fuzz_b.key "
    "tests/y/fuzz/corpus/fuzz_b build/obj/fuzz/fuzz_b.objs/c.d "
    "-- vendor/x/get.sh vendor/y/get.sh\n"
)


@pytest.fixture
def fake_make(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    """Put a fake `make` first on PATH and return the file of its calls."""
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    script = bin_dir / "make"
    script.write_text(_FAKE_MAKE, encoding="utf-8")
    script.chmod(0o755)
    listing = tmp_path / "listing"
    listing.write_text(_LISTING, encoding="utf-8")
    monkeypatch.setenv("PATH", f"{bin_dir}{os.pathsep}{os.environ['PATH']}")
    monkeypatch.setenv("FAKE_CALLS", str(tmp_path / "calls"))
    monkeypatch.setenv("FAKE_LISTING", str(listing))
    return tmp_path / "calls"


# Covers: fuzz-memory R16, R22, fuzz-explore R1
def test_the_listing_gives_each_harness_in_order(fake_make: Path) -> None:
    found = make.harnesses()

    assert found == [
        Harness(
            name="fuzz_a",
            program=Path("build/obj/fuzz/fuzz_a"),
            key_file=Path("build/obj/stamps/fuzz-fuzz_a.key"),
            seeds=Path("tests/x/fuzz/corpus/fuzz_a"),
            header_lists=(
                Path("build/obj/fuzz/fuzz_a.objs/a.d"),
                Path("build/obj/fuzz/fuzz_a.objs/b.d"),
            ),
            pins=(),
        ),
        Harness(
            name="fuzz_b",
            program=Path("build/obj/fuzz/fuzz_b"),
            key_file=Path("build/obj/stamps/fuzz-fuzz_b.key"),
            seeds=Path("tests/y/fuzz/corpus/fuzz_b"),
            header_lists=(Path("build/obj/fuzz/fuzz_b.objs/c.d"),),
            pins=(Path("vendor/x/get.sh"), Path("vendor/y/get.sh")),
        ),
    ]
    assert "_print-fuzz-harnesses" in fake_make.read_text()


# Covers: fuzz-memory R22, fuzz-explore R1
@pytest.mark.parametrize(
    "line",
    [
        "fuzz_a build/obj/fuzz/fuzz_a",
        "fuzz_a prog key seeds",
        "fuzz_a prog key seeds --",
        "fuzz_a prog key seeds -- pin",
        "fuzz_a prog key seeds a.d --",
    ],
)
def test_a_malformed_listing_line_is_an_error(
    fake_make: Path, tmp_path: Path, line: str
) -> None:
    (tmp_path / "listing").write_text(line + "\n", encoding="utf-8")

    with pytest.raises(make.MakeError, match="not a harness"):
        make.harnesses()


# Covers: fuzz-memory R22
def test_a_failing_listing_is_an_error(
    fake_make: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("FAKE_LISTING", "/nonexistent")

    with pytest.raises(make.MakeError, match="could not list the harnesses"):
        make.harnesses()


# Covers: fuzz-memory R16, R22
def test_the_build_keeps_going_and_gives_the_harnesses_that_linked(
    fake_make: Path, monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    monkeypatch.setenv("FAKE_BUILT", "fuzz_a")
    monkeypatch.setenv("FAKE_STATUS", "2")
    list_file = tmp_path / "built"

    built = make.build(list_file)

    assert built == {"fuzz_a"}
    call = fake_make.read_text()
    assert "-k" in call.split()
    assert "_fuzz-programs" in call
    assert f"FUZZ_BUILT={list_file}" in call


# Covers: fuzz-memory R22
def test_a_build_that_links_nothing_gives_no_names(
    fake_make: Path, monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    monkeypatch.setenv("FAKE_BUILT", "")
    monkeypatch.setenv("FAKE_STATUS", "2")

    assert make.build(tmp_path / "built") == set()


# Covers: fuzz-memory R17
def test_the_builds_output_goes_to_stderr_not_stdout(
    fake_make: Path,
    monkeypatch: pytest.MonkeyPatch,
    tmp_path: Path,
    capfd: pytest.CaptureFixture[str],
) -> None:
    monkeypatch.setenv("FAKE_BUILT", "fuzz_a")

    make.build(tmp_path / "built")

    captured = capfd.readouterr()
    assert captured.out == ""
    assert "output of the build" in captured.err
