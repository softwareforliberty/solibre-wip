"""A signal to the recorder, and a sanitizer's program under it."""

from __future__ import annotations

import os
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

import pytest
from inputtrace.helpers import Recorder, inputs_of

from tools.inputtrace import cli

pytestmark = pytest.mark.subprocess

_REPO = Path(__file__).resolve().parents[2]
_LEAKY = """
#include <stdlib.h>
int main(void) {
  volatile char* leaked = malloc(16);
  leaked[0] = 1;
  leaked = NULL;
  return 0;
}
"""


def _gone(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return True
    return False


def _wait_for(path: Path) -> None:
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        if path.exists() and path.read_text().endswith("\n"):
            return
        time.sleep(0.05)
    pytest.fail(f"{path} was not written")


def _start(probe: Path, root: Path, pids: Path) -> subprocess.Popen[str]:
    return subprocess.Popen(  # noqa: S603 - this repository's own module
        [
            sys.executable,
            "-m",
            "tools.inputtrace",
            "--root",
            str(root),
            "--limit-ms",
            "60000",
            "--",
            str(probe),
            "sleep-with-child",
            str(pids),
        ],
        cwd=_REPO,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )


# Covers: gate-speed-3 R28
@pytest.mark.parametrize(
    ("number", "status"), [(signal.SIGTERM, 143), (signal.SIGINT, 130)]
)
def test_a_signal_ends_the_run_with_no_process_left_and_nothing_on_stdout(
    probe: Path, root: Path, number: signal.Signals, status: int
) -> None:
    pids = root / "pid"
    recorder = _start(probe, root, pids)
    _wait_for(pids)
    child = int(pids.read_text())
    recorder.send_signal(number)
    stdout, _stderr = recorder.communicate(timeout=30)
    assert (recorder.returncode, stdout) == (status, "")
    assert _gone(child)


# Covers: gate-speed-3 R27
def test_a_program_built_with_the_address_sanitizer_traces_to_inputs_of(
    record: Recorder, tmp_path: Path
) -> None:
    source = tmp_path / "leaky.c"
    source.write_text(_LEAKY)
    program = tmp_path / "leaky"
    compiler = shutil.which("cc") or "cc"
    built = subprocess.run(  # noqa: S603 - a fixed compiler command
        [compiler, "-fsanitize=address", "-o", str(program), str(source)],
        check=False,
        capture_output=True,
    )
    if built.returncode != 0:
        pytest.skip("this compiler has no address sanitizer")
    assert inputs_of(record, str(program)).startswith("inputs ")


# Covers: gate-speed-3 R27
@pytest.mark.parametrize(
    ("given", "made"),
    [
        ({}, "detect_leaks=0"),
        ({"ASAN_OPTIONS": "abort_on_error=1"}, "abort_on_error=1:detect_leaks=0"),
    ],
)
def test_leak_detection_is_off_and_other_sanitizer_options_stay(
    given: dict[str, str], made: str
) -> None:
    assert cli._environment(given)["ASAN_OPTIONS"] == made
