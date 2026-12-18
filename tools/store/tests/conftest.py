"""Fixtures of the store's tests: a stand-in compiler that counts its runs."""

from __future__ import annotations

import subprocess
import time
from collections.abc import Callable, Sequence
from pathlib import Path

import pytest

from tools.store import main
from tools.store.tests.helpers import Linked

_ROOT = Path(__file__).resolve().parents[3]

_STUB = """#!/bin/sh
# A stand-in compiler. With STUB_LOG set, it logs each real compile or link;
# with STUB_PRE_LOG set, each preprocessing.
if [ "${0##*/}" = stubar ]; then
  [ "$1" != --version ] || { echo "stub 1"; exit 0; }
  [ -z "$STUB_LOG" ] || echo "$0 ${2##*/}" >>"$STUB_LOG"
  [ -z "$STUB_SLEEP" ] || sleep "$STUB_SLEEP"
  [ -z "$STUB_FAIL" ] || { echo "stub: failing" >&2; exit "$STUB_FAIL"; }
  out="$2"
  shift 2
  cat "$@" >"$out"
  exit 0
fi
out=
dep=
target=
pre=
src=
objs=
while [ $# -gt 0 ]; do
  case "$1" in
    --version) echo "stub 1"; exit 0 ;;
    -E) pre=1 ;;
    -o) out="$2"; shift ;;
    -MF) dep="$2"; shift ;;
    -MT) target="$2"; shift ;;
    -I | -D | -include | -isystem | -iquote) shift ;;
    --ld-path=* | -c | -I* | -D* | -M* | -O* | -f* | -W* | -l* | --*) ;;
    *.cc | *.c) src="$1" ;;
    *) objs="$objs $1" ;;
  esac
  shift
done
if [ -n "$pre" ]; then
  [ -z "$STUB_PRE_LOG" ] || echo "${src##*/}" >>"$STUB_PRE_LOG"
  [ -z "$dep" ] || printf '%s: %s\\n' "$target" "$STUB_HEADER" >"$dep"
  cat "$src"
  exit 0
fi
[ -z "$STUB_LOG" ] || echo "$0 ${out##*/}" >>"$STUB_LOG"
[ -z "$STUB_SLEEP" ] || sleep "$STUB_SLEEP"
[ -z "$STUB_FAIL" ] || { echo "stub: failing" >&2; exit "$STUB_FAIL"; }
if [ -n "$src" ]; then
  cp "$src" "$out"
else
  cat $objs >"$out"
fi
case "$out" in *.o) echo notes >"${out%.o}.gcno" ;; *) ;; esac
"""


@pytest.fixture
def stub_compiler(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    """Make a stand-in compiler, and the log of what it compiled."""
    folder = tmp_path / "bin"
    folder.mkdir()
    compiler = folder / "stubcc"
    compiler.write_text(_STUB, encoding="utf-8")
    compiler.chmod(0o755)
    archiver = folder / "stubar"
    archiver.write_text(_STUB, encoding="utf-8")
    archiver.chmod(0o755)
    monkeypatch.setenv("STUB_LOG", str(tmp_path / "compiles.log"))
    monkeypatch.setenv("STUB_HEADER", "inc/a.h")
    return compiler


@pytest.fixture
def linked(tmp_path: Path, stub_compiler: Path) -> Linked:
    """Compile a source into a store and link the unit into a program."""
    store = tmp_path / "store"
    work = tmp_path / "work"
    work.mkdir()
    source = tmp_path / "a.cc"
    source.write_text("int a;\n", encoding="utf-8")
    found = Linked(store, work, work / "a.key", work / "prog.key")
    compile_ = ["compile", "--unit", str(found.unit)]
    compile_ += ["--deps", str(work / "a.d"), "--", str(stub_compiler)]
    assert found.run([*compile_, "-c", str(source)]) == 0
    link = ["link", "--program", str(found.program), "--exe", str(work / "prog")]
    assert found.run([*link, "--", str(stub_compiler), str(found.unit)]) == 0
    return found


@pytest.fixture
def usage_error(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> Callable[[Sequence[str]], None]:
    """Return a check that a command in an empty store is a usage error."""

    def check(arguments: Sequence[str]) -> None:
        assert main(["--store", str(tmp_path), *arguments]) == 2
        assert capsys.readouterr().err.startswith("store: ")

    return check


def _run_two(command: Sequence[str], gap: float) -> tuple[int, int]:
    """Start a command twice, ``gap`` seconds apart, and wait for both."""
    first = subprocess.Popen(command, cwd=_ROOT)  # noqa: S603 - fixed arguments
    time.sleep(gap)
    second = subprocess.Popen(command, cwd=_ROOT)  # noqa: S603 - fixed arguments
    return first.wait(), second.wait()


@pytest.fixture
def run_twice(
    monkeypatch: pytest.MonkeyPatch,
) -> Callable[[Sequence[str]], tuple[int, int]]:
    """Return a function that runs a command twice at once, slowly."""
    monkeypatch.setenv("STUB_SLEEP", "1")
    return lambda command: _run_two(command, 0)


@pytest.fixture
def run_staggered() -> Callable[[Sequence[str]], tuple[int, int]]:
    """Return a function that starts a command twice, 0.1 s apart, and waits."""
    return lambda command: _run_two(command, 0.1)
