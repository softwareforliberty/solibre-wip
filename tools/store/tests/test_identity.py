"""Tests for a tool's identity and the step's kept copy of it."""

from __future__ import annotations

import hashlib
import os
import tempfile
from pathlib import Path

import pytest

from tools.store.errors import CommandNotFoundError
from tools.store.identity import file_digest, tool_identity


def _own_temporary_folder(folder: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """Have the identities kept in a temporary folder of the test's own."""
    temporary = folder / "tmp"
    temporary.mkdir()
    monkeypatch.setattr(tempfile, "tempdir", str(temporary))


def _tool(folder: Path, version: str) -> tuple[Path, Path]:
    """Make a tool that says its version and counts each run in a file."""
    runs = folder / "runs"
    tool = folder / "tool"
    tool.write_text(
        f'#!/bin/sh\necho run >>"{runs}"\necho "tool {version}"\n', encoding="utf-8"
    )
    tool.chmod(0o755)
    return tool, runs


def test_the_identity_holds_the_version_and_the_tool_s_hash(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    _own_temporary_folder(tmp_path, monkeypatch)
    tool, _ = _tool(tmp_path, "1.0")

    said, digest = tool_identity(str(tool)).rsplit("\n", 1)

    assert said == "tool 1.0\n"
    assert len(digest) == 64


def test_a_second_ask_in_the_same_step_runs_the_tool_no_more(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    _own_temporary_folder(tmp_path, monkeypatch)
    tool, runs = _tool(tmp_path, "1.0")

    first = tool_identity(str(tool))
    second = tool_identity(str(tool))

    assert first == second
    assert runs.read_text(encoding="utf-8").count("run") == 1


def test_a_changed_tool_gets_its_new_identity(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    _own_temporary_folder(tmp_path, monkeypatch)
    tool, _ = _tool(tmp_path, "1.0")
    first = tool_identity(str(tool))
    _tool(tmp_path, "2.0")
    later = os.stat(tool).st_mtime_ns + 1_000_000_000
    os.utime(tool, ns=(later, later))

    assert tool_identity(str(tool)) != first
    assert tool_identity(str(tool)).startswith("tool 2.0\n")


def test_a_file_s_digest_follows_its_bytes(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    _own_temporary_folder(tmp_path, monkeypatch)
    library = tmp_path / "libone.a"
    library.write_bytes(b"one")
    first = file_digest(library)
    library.write_bytes(b"two!")

    assert first == hashlib.sha256(b"one").hexdigest()
    assert file_digest(library) == hashlib.sha256(b"two!").hexdigest()


def test_a_tool_that_is_not_there_cannot_be_run(tmp_path: Path) -> None:
    with pytest.raises(CommandNotFoundError):
        tool_identity(str(tmp_path / "none"))
