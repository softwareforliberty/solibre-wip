"""The runs whose inputs are unknown, and the status and line that say so."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

from tools.inputtrace import cli, digest, trace
from tools.inputtrace.tests.helpers import Recorder
from tools.inputtrace.tests.supervise import supervised


def _gone(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return True
    return False


# Covers: gate-speed-3 R28
def test_a_program_that_exits_other_than_0_is_unknown(
    record: Recorder, probe: Path
) -> None:
    done = record(str(probe), "exit", "3")
    assert (done.status, done.stdout) == (3, "unknown exit 3\n")


# Covers: gate-speed-3 R28
def test_a_program_killed_by_a_signal_is_unknown_with_128_plus_the_signal(
    record: Recorder, probe: Path
) -> None:
    done = record(str(probe), "abort")
    assert (done.status, done.stdout) == (3, "unknown exit 134\n")


# Covers: gate-speed-3 R28
def test_a_program_that_cannot_run_is_unknown(record: Recorder, root: Path) -> None:
    done = record(str(root / "missing"))
    assert (done.status, done.stdout) == (3, "unknown exit 127\n")


# Covers: gate-speed-3 R28
def test_a_run_past_its_limit_is_unknown_and_leaves_no_process(
    record: Recorder, probe: Path, root: Path
) -> None:
    pids = root / "pid"
    done = record(str(probe), "sleep-with-child", str(pids), limit_ms=2000)
    assert (done.status, done.stdout) == (3, "unknown timed out\n")
    assert _gone(int(pids.read_text()))


# Covers: gate-speed-3 R28
def test_a_path_it_cannot_read_is_unknown(record: Recorder, probe: Path) -> None:
    done = record(str(probe), "bad-pointer")
    assert done.status == 3
    assert re.fullmatch(r"unknown cannot read a path of process \d+\n", done.stdout)


# Covers: gate-speed-3 R28
def test_a_descriptor_it_cannot_resolve_is_unknown(
    record: Recorder, probe: Path
) -> None:
    done = record(str(probe), "bad-descriptor", "x")
    assert done.status == 3
    assert re.fullmatch(
        r"unknown cannot resolve descriptor 99 of process \d+\n", done.stdout
    )


# Covers: gate-speed-3 R28
def test_a_process_that_is_no_longer_dumpable_cannot_be_traced(
    record: Recorder, probe: Path, root: Path
) -> None:
    done = record(str(probe), "undumpable", "read", str(root / "a"))
    assert done.status == 3
    assert re.fullmatch(r"unknown cannot trace process \d+\n", done.stdout)


# Covers: gate-speed-3 R28
def test_a_process_that_changes_its_root_is_unknown(
    record: Recorder, probe: Path, root: Path
) -> None:
    done = record(str(probe), "chroot", str(root), "read", "a")
    assert done.status == 3
    assert re.fullmatch(
        r"unknown process \d+ changed its root or mounts\n", done.stdout
    )


# Covers: gate-speed-3 R28
def test_a_process_that_changes_its_mount_namespace_is_unknown(
    record: Recorder, probe: Path
) -> None:
    refused = subprocess.run(  # noqa: S603 - a fixed command
        [shutil.which("unshare") or "unshare", "--mount", "true"],
        check=False,
        capture_output=True,
    )
    if refused.returncode != 0:
        pytest.skip("this step may not make a mount namespace")
    done = record(str(probe), "unshare-mounts")
    assert done.status == 3
    assert re.fullmatch(
        r"unknown process \d+ changed its root or mounts\n", done.stdout
    )


# Covers: gate-speed-3 R28
def test_a_changed_mount_namespace_is_a_changed_root_or_mounts(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setattr(trace, "_namespace", lambda _pid: ("/", "mnt:[2]"))
    run = trace._Run(None, 1, ("/", "mnt:[1]"))  # type: ignore[arg-type]
    with pytest.raises(trace.TraceError, match="process 7 changed its root or mounts"):
        trace._check_root(run, 7)


# Covers: gate-speed-3 R28
def test_a_mount_is_a_changed_mount_whatever_the_namespace(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setattr(trace, "_namespace", lambda _pid: ("/", "mnt:[1]"))
    run = trace._Run(None, 1, ("/", "mnt:[1]"))  # type: ignore[arg-type]
    with pytest.raises(trace.TraceError, match="process 7 changed its root or mounts"):
        trace._check_root(run, 7, mounts=True)


# Covers: gate-speed-3 R28
def test_a_working_folder_it_cannot_resolve_is_named(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    def refuse(_pid: int, _name: str) -> str:
        raise OSError

    monkeypatch.setattr(trace, "_link", refuse)
    with pytest.raises(
        trace.TraceError,
        match="cannot resolve the working folder of process 7",
    ):
        trace._base(7, None)


# Covers: gate-speed-3 R28
def test_a_machine_without_a_table_is_unknown(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    class Uname:
        machine = "riscv64"

    monkeypatch.setattr(os, "uname", Uname)
    status = cli.main(["--root", "/", "--limit-ms", "1000", "true"], {})
    assert (status, capsys.readouterr().out) == (
        3,
        "unknown no syscall table for riscv64\n",
    )


# Covers: gate-speed-3 R28
def test_an_input_it_cannot_read_is_unknown(
    monkeypatch: pytest.MonkeyPatch, probe: Path, tmp_path: Path
) -> None:
    def refuse(_found: object) -> str:
        raise digest.CannotReadError("/os/a")

    monkeypatch.setattr(digest, "digest", refuse)
    args = ["--root", str(tmp_path), "--limit-ms", "20000", str(probe)]
    done = supervised(lambda: cli.main(args, dict(os.environ)), seconds=30)
    assert (done.status, done.stdout) == (3, "unknown cannot read /os/a\n")
