"""Records made from a real ``cc -E`` under the recorder, and found again."""

from __future__ import annotations

import os
import stat
import tempfile
from collections.abc import Mapping
from pathlib import Path

import pytest

from tools.store import unit_records
from tools.store.unit_records import (
    Found,
    UnitCommand,
    UnknownInputs,
    Values,
)

IMAGE = "sha256:" + "1" * 64
OBJECT = "cd" + "1" * 62
SOURCE = """#include "a.h"
#if __has_include("opt.h")
#include "opt.h"
#endif
int main(void) { return A; }
"""


class Project:
    """A temporary tree with a C unit, and a store to record it into."""

    def __init__(self, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
        self.store = tmp_path / "store"
        self.root = tmp_path / "root"
        for folder in ("src", "inc1", "inc2"):
            (self.root / folder).mkdir(parents=True)
        (self.root / "src" / "main.c").write_text(SOURCE, encoding="utf-8")
        (self.root / "inc2" / "a.h").write_text("#define A 0\n", encoding="utf-8")
        self.args = [
            "-I",
            str(self.root / "inc1"),
            "-I",
            str(self.root / "inc2"),
            "-c",
            str(self.root / "src" / "main.c"),
        ]
        self.unit = UnitCommand(tmp_path / "main.key", ("cc", *self.args))
        self.env: dict[str, str] = dict(os.environ)
        monkeypatch.chdir(tmp_path)

    def find(self, env: Mapping[str, str] | None = None) -> Found:
        return unit_records.find(
            self.store,
            self.unit,
            self.root,
            IMAGE,
            self.env if env is None else env,
            ("t",),
            Values(),
        )

    def record(self) -> unit_records.Traced:
        traced = unit_records.traced_preprocess("cc", self.args, self.root, self.env)
        end = self.find().end
        unit_records.record(self.store, end, traced.inputs, Values())
        unit_records.record_object(self.store, end, ("t",), OBJECT)
        return traced

    def matches(self) -> bool:
        return self.find().record is not None


@pytest.fixture
def project(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Project:
    return Project(tmp_path, monkeypatch)


# Covers: mutation-build-reuse R2, R3, R4
def test_an_unchanged_tree_matches_the_record(project: Project) -> None:
    traced = project.record()

    assert b"int main" in traced.preprocessed
    assert project.matches()


# Covers: mutation-build-reuse R3
def test_a_content_change_misses_even_with_the_time_set_back(project: Project) -> None:
    project.record()
    header = project.root / "inc2" / "a.h"
    before = header.stat()

    header.write_text("#define A 1\n", encoding="utf-8")
    os.utime(header, ns=(before.st_atime_ns, before.st_mtime_ns))

    assert not project.matches()


# Covers: mutation-build-reuse R4
def test_a_header_added_earlier_on_the_include_path_misses(project: Project) -> None:
    project.record()

    (project.root / "inc1" / "a.h").write_text("#define A 2\n", encoding="utf-8")

    assert not project.matches()


# Covers: mutation-build-reuse R4
def test_a_file_that_has_include_probed_and_did_not_find_misses(
    project: Project,
) -> None:
    project.record()

    (project.root / "inc1" / "opt.h").write_text("#define B 1\n", encoding="utf-8")

    assert not project.matches()


# Covers: mutation-build-reuse R2
def test_a_set_preprocessor_variable_misses(project: Project) -> None:
    project.record()

    assert (
        project.find({**project.env, "CPATH": str(project.root / "inc1")}).record
        is None
    )


# Covers: mutation-build-reuse R4, R9
def test_a_compile_that_fails_is_unknown(project: Project) -> None:
    (project.root / "inc2" / "a.h").unlink()

    with pytest.raises(UnknownInputs):
        unit_records.traced_preprocess("cc", project.args, project.root, project.env)


# Covers: mutation-build-reuse R3
def test_the_scratch_output_lies_in_tmp_and_is_removed(
    project: Project, tmp_path: Path
) -> None:
    log = tmp_path / "outputs.log"
    wrapper = tmp_path / "wrapper"
    wrapper.write_text(
        '#!/bin/sh\nfor arg; do\n  [ "$prev" != -o ] || echo "$arg" >>'
        f'{log}\n  prev="$arg"\ndone\nexec cc "$@"\n',
        encoding="utf-8",
    )
    wrapper.chmod(wrapper.stat().st_mode | stat.S_IXUSR)

    unit_records.traced_preprocess(
        str(wrapper), project.args, project.root, project.env
    )

    (output,) = log.read_text(encoding="utf-8").split()
    assert Path(output).parent.parent == Path(tempfile.gettempdir())
    assert not Path(output).exists()
    assert not Path(output).parent.exists()
