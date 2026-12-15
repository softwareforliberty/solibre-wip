"""The recorder's command line, with the tracing replaced by a fake."""

from __future__ import annotations

import os
import signal
from collections.abc import Callable, Mapping, Sequence
from pathlib import Path

import pytest

from tools.inputtrace import cli, library, trace
from tools.inputtrace.inputs import Event, Kind
from tools.inputtrace.syscalls import Table

_ARGS = ["--root", "/os", "--limit-ms", "1500", "--", "prog", "a"]


class _Fake:
    """A stand-in for `trace.record` that keeps what it was given."""

    def __init__(self) -> None:
        self.result = trace.Trace([], 0)
        self.program: list[str] = []
        self.table: Table | None = None
        self.env: dict[str, str] = {}
        self.limit_seconds = 0.0
        self.stopped_at_start = -1

    def __call__(
        self,
        program: Sequence[str],
        *,
        table: Table,
        env: Mapping[str, str],
        limit_seconds: float,
        stopped: Callable[[], int],
    ) -> trace.Trace:
        self.program = list(program)
        self.table = table
        self.env = dict(env)
        self.limit_seconds = limit_seconds
        self.stopped_at_start = stopped()
        return self.result


@pytest.fixture
def fake(monkeypatch: pytest.MonkeyPatch) -> _Fake:
    """Replace the tracing with a fake that ran the program and read nothing."""
    made = _Fake()
    monkeypatch.setattr(trace, "record", made)
    return made


# Covers: gate-speed-3 R27
@pytest.mark.parametrize(
    ("given", "made"),
    [
        ({}, "detect_leaks=0"),
        ({"ASAN_OPTIONS": ""}, "detect_leaks=0"),
        ({"ASAN_OPTIONS": "abort_on_error=1"}, "abort_on_error=1:detect_leaks=0"),
    ],
)
def test_leak_detection_is_off_and_other_sanitizer_options_stay(
    given: dict[str, str], made: str
) -> None:
    assert library.environment(given)["ASAN_OPTIONS"] == made


# Covers: gate-speed-3 R27
def test_the_environment_keeps_every_other_variable_and_the_callers_own() -> None:
    given = {"A": "1"}
    assert library.environment(given) == {"A": "1", "ASAN_OPTIONS": "detect_leaks=0"}
    assert given == {"A": "1"}


# Covers: gate-speed-3 R27
def test_the_options_are_a_root_a_limit_and_a_program() -> None:
    options = cli._parse(_ARGS)
    assert options.root == Path("/os")
    assert isinstance(options.root, Path)
    assert options.limit_ms == 1500
    assert options.program == ["prog", "a"]


# Covers: gate-speed-3 R27
@pytest.mark.parametrize(
    "args",
    [
        ["--limit-ms", "5", "--", "prog"],
        ["--root", "/os", "--", "prog"],
        ["--root", "/os", "--limit-ms", "5"],
        ["--root", "/os", "--limit-ms", "soon", "--", "prog"],
    ],
)
def test_a_missing_or_malformed_option_is_a_usage_error(args: list[str]) -> None:
    with pytest.raises(SystemExit) as raised:
        cli._parse(args)
    assert raised.value.code == 2


# Covers: gate-speed-3 R27
def test_the_usage_names_the_module(capsys: pytest.CaptureFixture[str]) -> None:
    with pytest.raises(SystemExit):
        cli._parse([])
    assert "usage: python -m tools.inputtrace" in capsys.readouterr().err


# Covers: gate-speed-3 R27
def test_the_program_runs_with_the_limit_in_seconds_and_no_signal_pending(
    fake: _Fake,
) -> None:
    assert cli.main(_ARGS, {"A": "1"}) == 0
    assert fake.program == ["prog", "a"]
    assert fake.limit_seconds == 1.5
    assert fake.env == {"A": "1", "ASAN_OPTIONS": "detect_leaks=0"}
    assert fake.stopped_at_start == 0
    assert fake.table is not None
    assert fake.table.machine in ("x86_64", "aarch64", "arm64")


# Covers: gate-speed-3 R28
@pytest.mark.parametrize(
    ("number", "status"), [(signal.SIGTERM, 143), (signal.SIGINT, 130)]
)
def test_a_signal_during_the_run_ends_it_with_128_plus_its_number(
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
    number: signal.Signals,
    status: int,
) -> None:
    def record(*_args: object, stopped: Callable[[], int], **_kw: object) -> None:
        os.kill(os.getpid(), number)
        raise trace.StoppedError(stopped())

    monkeypatch.setattr(trace, "record", record)
    before = (signal.getsignal(signal.SIGINT), signal.getsignal(signal.SIGTERM))
    assert cli.main(_ARGS, {}) == status
    assert capsys.readouterr().out == ""
    after = (signal.getsignal(signal.SIGINT), signal.getsignal(signal.SIGTERM))
    assert after == before


# Covers: gate-speed-3 R28
def test_a_program_that_exits_other_than_0_is_unknown_with_its_status(
    fake: _Fake, capsys: pytest.CaptureFixture[str]
) -> None:
    fake.result = trace.Trace([], 7)
    assert cli.main(_ARGS, {}) == 3
    assert capsys.readouterr().out == "unknown exit 7\n"


# Covers: gate-speed-3 R28
def test_a_run_that_cannot_be_known_prints_why(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    def record(*_args: object, **_kw: object) -> None:
        raise trace.TraceError("timed out")

    monkeypatch.setattr(trace, "record", record)
    assert cli.main(_ARGS, {}) == 3
    assert capsys.readouterr().out == "unknown timed out\n"


def _digest_keeps_and_follows(
    args: list[str],
    capsys: pytest.CaptureFixture[str],
    ignored: Path,
    read: Path,
) -> None:
    """Check a change to ``ignored`` keeps the digest and one to ``read`` doesn't."""
    assert cli.main(args, {}) == 0
    first = capsys.readouterr().out
    ignored.write_text("changed")
    assert cli.main(args, {}) == 0
    assert capsys.readouterr().out == first
    read.write_text("changed")
    assert cli.main(args, {}) == 0
    assert capsys.readouterr().out != first


# Covers: gate-speed-3 R15
def test_only_the_inputs_inside_the_root_are_digested(
    fake: _Fake, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    outside = tmp_path / "elsewhere"
    outside.write_text("y")
    root = tmp_path / "root"
    root.mkdir()
    (root / "a").write_text("x")
    fake.result = trace.Trace(
        [Event(Kind.READ, str(root / "a"), True), Event(Kind.READ, str(outside), True)],
        0,
    )
    args = ["--root", str(root), "--limit-ms", "5", "--", "prog"]
    _digest_keeps_and_follows(args, capsys, outside, root / "a")


# Covers: gate-speed-3 R30
def test_the_program_run_is_not_one_of_its_inputs(
    fake: _Fake, tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    # The caller keys the program by what it was built from; its bytes,
    # which hold the store's random stage folder, change when it is
    # rebuilt, and would change the digest with them.
    root = tmp_path / "root"
    root.mkdir()
    program = root / "prog"
    program.write_text("one build")
    (root / "a").write_text("x")
    fake.result = trace.Trace(
        [
            Event(Kind.EXEC, str(program), True),
            Event(Kind.READ, str(program), True),
            Event(Kind.READ, str(root / "a"), True),
        ],
        0,
    )
    args = ["--root", str(root), "--limit-ms", "5", "--", str(program)]
    _digest_keeps_and_follows(args, capsys, program, root / "a")
