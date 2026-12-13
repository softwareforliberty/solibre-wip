"""Helpers shared by the store's tests."""

from __future__ import annotations

from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from tools.store import main


@dataclass(frozen=True)
class Linked:
    """A program of one unit, linked into a store, and where its files are."""

    store: Path
    work: Path
    unit: Path
    program: Path

    def run(self, args: Sequence[str]) -> int:
        """Run a store command on the store."""
        return main(["--store", str(self.store), *args])


WRAPPER = """#!/bin/sh
# Logs how the real compiler was run, and fails a traced preprocess on demand.
[ "$1" = --version ] || echo "$*" >>{log}
case " $* " in
  *" -E "*"-o "*) [ -z "$FAIL_TRACED" ] || exit 1 ;;
  *) ;;
esac
exec cc "$@"
"""
