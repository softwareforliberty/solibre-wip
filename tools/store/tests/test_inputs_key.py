"""The store's inputs key: a command's key, the same when its inputs are."""

# Covers: lint-test-caches R2, R3, R6
from __future__ import annotations

import gzip
import shutil
import stat
from pathlib import Path

import pytest

from tools.store import main
from tools.store.tests.helpers import WRAPPER

IMAGE = "sha256:" + "1" * 64


class Source:
    """One C source with an include path, and the inputs command over it."""

    def __init__(
        self,
        tmp_path: Path,
        monkeypatch: pytest.MonkeyPatch,
        capsys: pytest.CaptureFixture[str],
    ) -> None:
        self.store = tmp_path / "store"
        self.root = tmp_path / "root"
        for folder in ("src", "inc1", "inc2"):
            (self.root / folder).mkdir(parents=True)
        self.source = self.root / "src" / "main.c"
        self.source.write_text('#include "a.h"\nint x = A;\n', encoding="utf-8")
        self.header = self.root / "inc2" / "a.h"
        self.header.write_text("#define A 0\n", encoding="utf-8")
        self.log = tmp_path / "runs.log"
        self.compiler = tmp_path / "wrapper"
        self.compiler.write_text(WRAPPER.format(log=self.log), encoding="utf-8")
        self.compiler.chmod(self.compiler.stat().st_mode | stat.S_IXUSR)
        self.capsys = capsys
        self.flags = ["-I", str(self.root / "inc1"), "-I", str(self.root / "inc2")]
        monkeypatch.chdir(tmp_path)

    def run(self, image: str = IMAGE) -> int:
        return main(
            [
                "--store",
                str(self.store),
                "inputs",
                "--image",
                image,
                "--root",
                str(self.root),
                "--",
                str(self.compiler),
                "-E",
                "-CC",
                *self.flags,
                str(self.source),
            ]
        )

    def key(self, image: str = IMAGE) -> str:
        assert self.run(image) == 0
        return self.capsys.readouterr().out.strip()

    def traces(self) -> int:
        if not self.log.exists():
            return 0
        return len(self.log.read_text(encoding="utf-8").splitlines())

    def records(self) -> list[Path]:
        return sorted((self.store / "units").glob("??/*"))


@pytest.fixture
def source(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> Source:
    return Source(tmp_path, monkeypatch, capsys)


def test_the_key_is_64_hex_digits_made_by_one_trace_and_one_record(
    source: Source,
) -> None:
    key = source.key()

    assert len(key) == 64
    assert int(key, 16) >= 0
    assert source.traces() == 1
    assert len(source.records()) == 1


def test_a_hit_gives_the_same_key_with_no_trace(source: Source) -> None:
    first = source.key()

    assert source.key() == first
    assert source.traces() == 1


def test_a_touched_file_with_the_same_content_keeps_the_key(source: Source) -> None:
    first = source.key()
    source.header.write_bytes(source.header.read_bytes())
    source.header.touch()

    assert source.key() == first
    assert source.traces() == 1


def test_a_changed_header_gives_a_new_key_and_changing_it_back_the_old(
    source: Source,
) -> None:
    first = source.key()
    source.header.write_text("#define A 1\n", encoding="utf-8")

    assert source.key() != first
    source.header.write_text("#define A 0\n", encoding="utf-8")
    assert source.key() == first
    assert source.traces() == 2


def test_a_header_added_where_one_was_looked_for_gives_a_new_key(
    source: Source,
) -> None:
    first = source.key()
    (source.root / "inc1" / "a.h").write_text("#define A 7\n", encoding="utf-8")

    assert source.key() != first


def test_a_changed_argument_gives_a_new_key(source: Source) -> None:
    first = source.key()
    source.flags.append("-DB=1")

    assert source.key() != first


def test_another_image_gives_a_new_key(source: Source) -> None:
    assert source.key() != source.key("sha256:" + "2" * 64)


def test_a_record_trimmed_then_the_tree_changed_gives_a_new_key(
    source: Source,
) -> None:
    first = source.key()
    root = source.records()
    assert len(root) == 1
    source.header.write_text("#define A 1\n", encoding="utf-8")
    second = source.key()
    shutil.rmtree(root[0])
    source.header.write_text("#define A 2\n", encoding="utf-8")

    assert len({first, second, source.key()}) == 3


def test_the_same_state_after_a_trim_gives_the_same_key(source: Source) -> None:
    first = source.key()
    for record in source.records():
        shutil.rmtree(record)

    assert source.key() == first
    assert source.traces() == 2


def test_an_unreadable_record_is_a_miss_that_still_gives_the_key(
    source: Source,
) -> None:
    first = source.key()
    inputs = source.records()[0] / "inputs"
    inputs.write_bytes(b"not gzip")

    assert source.key() == first
    inputs.write_bytes(gzip.compress(b"nonsense\tx\n"))
    assert source.key() == first


def test_a_trace_failure_exits_3_with_the_reason(
    source: Source, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("FAIL_TRACED", "1")

    assert source.run() == 3

    captured = source.capsys.readouterr()
    assert captured.out == ""
    assert captured.err.startswith("store: no inputs key: ")


def code_keys(source: Source, lines: Path) -> tuple[str, str]:
    """Run the inputs command with --code; return its inputs and code keys."""
    assert (
        main(
            [
                "--store",
                str(source.store),
                "inputs",
                "--image",
                IMAGE,
                "--root",
                str(source.root),
                "--code",
                str(lines),
                "--",
                str(source.compiler),
                "-E",
                "-CC",
                *source.flags,
                str(source.source),
            ]
        )
        == 0
    )
    inputs, code = source.capsys.readouterr().out.split()
    return inputs, code


def test_code_gives_the_same_inputs_key_and_the_lines(
    source: Source, tmp_path: Path
) -> None:
    first = source.key()
    lines = tmp_path / "lines"

    inputs, code = code_keys(source, lines)

    assert inputs == first
    assert len(code) == 64
    assert code != inputs
    assert f"\t{source.header}\t" in lines.read_text(encoding="utf-8")


def test_a_comment_only_change_keeps_the_code_key(
    source: Source, tmp_path: Path
) -> None:
    lines = tmp_path / "lines"
    inputs, code = code_keys(source, lines)
    source.header.write_text("/// A's value.\n#define A 0\n", encoding="utf-8")

    changed_inputs, changed_code = code_keys(source, lines)

    assert changed_inputs != inputs
    assert changed_code == code


def test_a_code_change_changes_the_code_key(source: Source, tmp_path: Path) -> None:
    lines = tmp_path / "lines"
    _, code = code_keys(source, lines)
    source.header.write_text("#define A 1\n", encoding="utf-8")

    assert code_keys(source, lines)[1] != code


@pytest.mark.parametrize(
    "argv",
    [
        ["inputs", "--root", "/r", "--", "cc"],
        ["inputs", "--image", "i", "--", "cc"],
        ["inputs", "--image", "i", "--root", "/r", "--"],
        ["inputs", "--image", "i", "--root", "/r"],
        [
            "inputs",
            "--image",
            "i",
            "--root",
            "/r",
            "--code",
            "a",
            "--code",
            "b",
            "--",
            "cc",
        ],
    ],
)
def test_a_usage_error_exits_2(source: Source, argv: list[str]) -> None:
    assert main(["--store", str(source.store), *argv]) == 2
    assert source.capsys.readouterr().err.startswith("store: ")
