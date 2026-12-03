"""Fixtures of the store's tests: a stand-in compiler that counts its runs."""

from __future__ import annotations

from pathlib import Path

import pytest

_STUB = """#!/bin/sh
# A stand-in compiler. With STUB_LOG set, it logs each real compile or link.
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
