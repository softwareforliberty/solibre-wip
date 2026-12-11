"""The recorder's handling of a traced process's stops, with no process traced."""

from __future__ import annotations

import ctypes
import errno
import os
import signal
from collections.abc import Callable

import pytest

from tools.inputtrace import trace
from tools.inputtrace.inputs import Event, Kind
from tools.inputtrace.syscalls import PathArg, Request, Syscall, Table

_TABLE = Table(
    "test",
    0xC000003E,
    {
        1: Syscall("open", (PathArg(0, None, Kind.READ),)),
        2: Syscall("chroot", (PathArg(0, None, Kind.STAT),), root=True),
        3: Syscall("mount", root=True, mounts=True),
    },
)


def _run(*pids: int) -> trace._Run:
    return trace._Run(
        _TABLE, 100, ("/", "mnt:[1]"), {pid: trace._Process() for pid in pids}
    )


def _stopped(sig: int, event: int = 0) -> int:
    return (event << 16) | (sig << 8) | 0x7F


def _links(monkeypatch: pytest.MonkeyPatch, links: dict[str, str | None]) -> list[str]:
    asked: list[str] = []

    def link(pid: int, name: str) -> str:
        asked.append(f"{pid}/{name}")
        found = links.get(name)
        if found is None:
            raise OSError(errno.ENOENT, "gone")
        return found

    monkeypatch.setattr(trace, "_link", link)
    return asked


# Covers: gate-speed-3 R27
def test_an_absolute_path_is_itself(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(trace, "_read_string", lambda pid, address: b"/a/b")
    assert trace._resolve(7, Request(Kind.READ, 0x10, None)) == ["/a/b"]


# Covers: gate-speed-3 R27
def test_a_relative_path_is_joined_to_the_working_folder(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    asked = _links(monkeypatch, {"cwd": "/work"})
    monkeypatch.setattr(trace, "_read_string", lambda pid, address: b"a/b")
    assert trace._resolve(7, Request(Kind.READ, 0x10, None)) == ["/work/a/b"]
    assert asked == ["7/cwd"]


# Covers: gate-speed-3 R27
def test_the_working_folder_descriptor_means_the_working_folder(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    asked = _links(monkeypatch, {"cwd": "/work", "fd/5": "/other"})
    monkeypatch.setattr(trace, "_read_string", lambda pid, address: b"a")
    assert trace._resolve(7, Request(Kind.READ, 0x10, -100)) == ["/work/a"]
    assert asked == ["7/cwd"]


# Covers: gate-speed-3 R27
def test_a_path_relative_to_a_descriptor_is_joined_to_its_folder(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    asked = _links(monkeypatch, {"cwd": "/work", "fd/5": "/dir"})
    monkeypatch.setattr(trace, "_read_string", lambda pid, address: b"a")
    assert trace._resolve(7, Request(Kind.READ, 0x10, 5)) == ["/dir/a"]
    assert asked == ["7/fd/5"]


# Covers: gate-speed-3 R27
def test_an_empty_path_is_its_base(monkeypatch: pytest.MonkeyPatch) -> None:
    _links(monkeypatch, {"fd/5": "/dir"})
    monkeypatch.setattr(trace, "_read_string", lambda pid, address: b"")
    assert trace._resolve(7, Request(Kind.READ, 0x10, 5)) == ["/dir"]


# Covers: gate-speed-3 R27
def test_a_descriptor_that_is_not_a_folder_path_names_nothing(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _links(monkeypatch, {"fd/5": "pipe:[1]"})
    monkeypatch.setattr(trace, "_read_string", lambda pid, address: b"a")
    assert trace._resolve(7, Request(Kind.READ, 0x10, 5)) == []


# Covers: gate-speed-3 R27
def test_a_path_is_decoded_as_utf8_with_the_bytes_kept(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setattr(trace, "_read_string", lambda pid, address: b"/a\xff")
    assert trace._resolve(7, Request(Kind.READ, 0x10, None)) == [os.fsdecode(b"/a\xff")]


# Covers: gate-speed-3 R27
def test_a_listing_is_the_path_of_its_descriptor(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    asked = _links(monkeypatch, {"fd/9": "/listed"})
    assert trace._resolve(7, Request(Kind.LIST, None, None, fd=9)) == ["/listed"]
    assert asked == ["7/fd/9"]


# Covers: gate-speed-3 R28
@pytest.mark.parametrize(
    ("code", "message"),
    [
        (errno.EPERM, "cannot trace process 7"),
        (errno.EACCES, "cannot trace process 7"),
        (errno.EFAULT, "cannot read a path of process 7"),
        (errno.ESRCH, "cannot read a path of process 7"),
    ],
)
def test_a_path_that_cannot_be_read_is_a_trace_error(
    monkeypatch: pytest.MonkeyPatch, code: int, message: str
) -> None:
    def refuse(pid: int, address: int) -> bytes:
        raise OSError(code, "no")

    monkeypatch.setattr(trace, "_read_string", refuse)
    with pytest.raises(trace.TraceError) as raised:
        trace._resolve(7, Request(Kind.READ, 0x10, None))
    assert str(raised.value) == message


# Covers: gate-speed-3 R28
def test_a_descriptor_that_cannot_be_resolved_is_named(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _links(monkeypatch, {})
    with pytest.raises(trace.TraceError) as raised:
        trace._descriptor_path(7, 99)
    assert str(raised.value) == "cannot resolve descriptor 99 of process 7"


# Covers: gate-speed-3 R28
def test_a_working_folder_that_cannot_be_resolved_is_named(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _links(monkeypatch, {})
    with pytest.raises(trace.TraceError) as raised:
        trace._base(7, None)
    assert str(raised.value) == "cannot resolve the working folder of process 7"


# Covers: gate-speed-3 R28
def test_the_root_and_mount_namespace_are_a_processs_namespace(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    asked = _links(monkeypatch, {"root": "/", "ns/mnt": "mnt:[4]"})
    assert trace._namespace(7) == ("/", "mnt:[4]")
    assert asked == ["7/root", "7/ns/mnt"]


# Covers: gate-speed-3 R28
def test_a_namespace_that_cannot_be_read_is_a_trace_error(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _links(monkeypatch, {"root": "/"})
    with pytest.raises(trace.TraceError) as raised:
        trace._namespace(7)
    assert str(raised.value) == "cannot trace process 7"


# Covers: gate-speed-3 R28
def test_an_unchanged_root_is_fine_and_a_changed_one_is_named(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(7)
    monkeypatch.setattr(trace, "_namespace", lambda pid: ("/", "mnt:[1]"))
    trace._check_root(run, 7)
    monkeypatch.setattr(trace, "_namespace", lambda pid: ("/x", "mnt:[1]"))
    with pytest.raises(trace.TraceError) as raised:
        trace._check_root(run, 7)
    assert str(raised.value) == "process 7 changed its root or mounts"


# Covers: gate-speed-3 R27
def test_a_call_of_the_table_asks_for_each_path_it_names(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(7)
    seen: list[object] = []

    def requests(
        call: Syscall, args: tuple[int, ...], how: Callable[[int], int]
    ) -> list[Request]:
        seen.append((call.name, args))
        return [Request(Kind.READ, 1, None, follow=False), Request(Kind.STAT, 2, 3)]

    monkeypatch.setattr(trace, "requests", requests)
    monkeypatch.setattr(
        trace,
        "_resolve",
        lambda pid, request: [f"/p{request.path}", f"/q{request.path}"],
    )
    trace._enter(run, 7, 1, (1, 2, 3, 4, 5, 6))
    process = run.processes[7]
    assert process.call is _TABLE.calls[1]
    assert process.pending == [
        (Kind.READ, "/p1", False),
        (Kind.READ, "/q1", False),
        (Kind.STAT, "/p2", True),
        (Kind.STAT, "/q2", True),
    ]
    assert seen == [("open", (1, 2, 3, 4, 5, 6))]


# Covers: gate-speed-3 R27
def test_a_call_not_in_the_table_is_not_recorded() -> None:
    run = _run(7)
    _entered(run, _TABLE.calls[1])
    trace._enter(run, 7, 999, (0,) * 6)
    assert run.processes[7].call is None
    assert run.processes[7].pending is None


# Covers: gate-speed-3 R27
def test_the_open_how_reader_is_the_processs_own(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(7)
    readers: list[Callable[[int], int]] = []

    def requests(
        call: Syscall, args: tuple[int, ...], how: Callable[[int], int]
    ) -> list[Request]:
        readers.append(how)
        return []

    monkeypatch.setattr(trace, "requests", requests)
    monkeypatch.setattr(trace, "_how_flags", lambda pid: lambda address: pid + address)
    trace._enter(run, 7, 1, (0,) * 6)
    assert readers[0](10) == 17


def _entered(run: trace._Run, call: Syscall | None) -> None:
    process = run.processes[7]
    process.call = call
    process.pending = [(Kind.READ, "/a", True), (Kind.WRITE, "/b", False)]


# Covers: gate-speed-3 R27
@pytest.mark.parametrize(
    ("rval", "ok"),
    [(0, True), (5, True), (-1, False), (-4095, False), (-4096, True), (-5000, True)],
)
def test_a_call_worked_unless_it_returned_an_error_number(rval: int, ok: bool) -> None:
    run = _run(7)
    _entered(run, _TABLE.calls[1])
    trace._leave(run, 7, rval)
    assert run.events == [
        Event(Kind.READ, "/a", ok, True),
        Event(Kind.WRITE, "/b", ok, False),
    ]
    assert (run.processes[7].pending, run.processes[7].call) == (None, None)


# Covers: gate-speed-3 R27
def test_leaving_a_call_that_was_not_entered_records_nothing() -> None:
    run = _run(7)
    trace._leave(run, 7, 0)
    assert run.events == []


# Covers: gate-speed-3 R28
@pytest.mark.parametrize(
    ("number", "rval", "checked"),
    [
        (1, 0, None),
        (2, 0, False),
        (3, 0, True),
        (2, -1, None),
        (3, -1, None),
    ],
)
def test_a_call_that_may_change_the_root_is_checked_when_it_worked(
    monkeypatch: pytest.MonkeyPatch,
    number: int,
    rval: int,
    checked: bool | None,
) -> None:
    run = _run(7)
    calls: list[tuple[int, bool]] = []

    def check(_run: trace._Run, pid: int, *, mounts: bool = False) -> None:
        calls.append((pid, mounts))

    monkeypatch.setattr(trace, "_check_root", check)
    _entered(run, _TABLE.calls[number])
    trace._leave(run, 7, rval)
    assert calls == ([] if checked is None else [(7, checked)])


def _syscall_stop(
    monkeypatch: pytest.MonkeyPatch, *, op: int, arch: int = 0xC000003E
) -> list[tuple[str, int, int | tuple[int, ...]]]:
    seen: list[tuple[str, int, int | tuple[int, ...]]] = []
    monkeypatch.setattr(
        trace, "_syscall_info", lambda pid: (op, arch, 11, (1, 2, 3, 4, 5, 6), -2)
    )
    monkeypatch.setattr(
        trace,
        "_enter",
        lambda run, pid, number, args: seen.append(("enter", number, args)),
    )
    monkeypatch.setattr(
        trace, "_leave", lambda run, pid, rval: seen.append(("leave", pid, rval))
    )
    return seen


# Covers: gate-speed-3 R27
def test_the_first_stop_of_a_process_is_checked_and_continues_without_a_signal(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run()
    checked: list[int] = []
    monkeypatch.setattr(trace, "_check_root", lambda r, pid: checked.append(pid))
    assert trace._stop(run, 7, _stopped(signal.SIGSTOP)) == 0
    assert run.processes[7].started
    assert checked == [7]


# Covers: gate-speed-3 R27
def test_the_first_stop_by_another_signal_passes_it_on(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run()
    monkeypatch.setattr(trace, "_check_root", lambda r, pid: None)
    assert trace._stop(run, 7, _stopped(signal.SIGUSR1)) == signal.SIGUSR1


# Covers: gate-speed-3 R27
def test_a_syscall_entry_is_entered_with_its_number_and_arguments(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(7)
    run.processes[7].started = True
    seen = _syscall_stop(monkeypatch, op=1)
    assert trace._stop(run, 7, _stopped(0x85)) == 0
    assert seen == [("enter", 11, (1, 2, 3, 4, 5, 6))]


# Covers: gate-speed-3 R27
def test_a_syscall_exit_leaves_with_its_result(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(7)
    run.processes[7].started = True
    seen = _syscall_stop(monkeypatch, op=2)
    assert trace._stop(run, 7, _stopped(0x85)) == 0
    assert seen == [("leave", 7, -2)]


# Covers: gate-speed-3 R27
def test_a_syscall_stop_of_another_kind_does_nothing(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(7)
    run.processes[7].started = True
    seen = _syscall_stop(monkeypatch, op=3)
    assert trace._stop(run, 7, _stopped(0x85)) == 0
    assert seen == []


# Covers: gate-speed-3 R28
def test_a_syscall_of_another_architecture_is_named(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(7)
    run.processes[7].started = True
    _syscall_stop(monkeypatch, op=1, arch=0x40000003)
    with pytest.raises(trace.TraceError) as raised:
        trace._stop(run, 7, _stopped(0x85))
    assert str(raised.value) == "no syscall table for architecture 0x40000003"


# Covers: gate-speed-3 R27
@pytest.mark.parametrize("event", [1, 2, 3])
def test_a_new_process_is_followed(monkeypatch: pytest.MonkeyPatch, event: int) -> None:
    run = _run(7)
    run.processes[7].started = True
    asked: list[tuple[int, int, int]] = []

    def ptrace(request: int, pid: int, addr: int = 0, data: int = 0) -> None:
        asked.append((request, pid, addr))
        ctypes.c_ulong.from_address(data).value = 77

    monkeypatch.setattr(trace, "_ptrace", ptrace)
    assert trace._stop(run, 7, _stopped(signal.SIGTRAP, event)) == 0
    assert asked == [(0x4201, 7, 0)]
    assert 77 in run.processes
    assert not run.processes[77].started


# Covers: gate-speed-3 R27
def test_a_process_that_was_already_seen_keeps_its_state(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(7, 77)
    run.processes[7].started = True
    run.processes[77].started = True

    def ptrace(request: int, pid: int, addr: int = 0, data: int = 0) -> None:
        ctypes.c_ulong.from_address(data).value = 77

    monkeypatch.setattr(trace, "_ptrace", ptrace)
    trace._stop(run, 7, _stopped(signal.SIGTRAP, 1))
    assert run.processes[77].started


# Covers: gate-speed-3 R27
@pytest.mark.parametrize(
    ("sig", "event", "resumed"),
    [
        (signal.SIGTRAP, 0, 0),
        (signal.SIGTRAP, 4, 0),
        (signal.SIGUSR1, 0, signal.SIGUSR1),
        (signal.SIGCHLD, 4, signal.SIGCHLD),
    ],
)
def test_any_other_stop_resumes_with_its_signal_unless_it_is_a_trap(
    sig: int, event: int, resumed: int
) -> None:
    run = _run(7)
    run.processes[7].started = True
    assert trace._stop(run, 7, _stopped(sig, event)) == resumed


# Covers: gate-speed-3 R27
def test_a_stop_of_an_unseen_process_makes_it() -> None:
    run = _run()
    with pytest.raises(trace.TraceError):
        trace._stop(run, 7, _stopped(signal.SIGSTOP))
    assert 7 in run.processes


class _Clock:
    """A clock that moves only when it is read or slept on."""

    def __init__(self, ticks: list[float] | None = None) -> None:
        self.ticks = list(ticks or [])
        self.now = 0.0
        self.slept: list[float] = []

    def monotonic(self) -> float:
        if self.ticks:
            self.now = self.ticks.pop(0)
        return self.now

    def sleep(self, seconds: float) -> None:
        self.slept.append(seconds)


def _waits(
    monkeypatch: pytest.MonkeyPatch, *results: tuple[int, int] | type[Exception]
) -> list[tuple[int, int]]:
    asked: list[tuple[int, int]] = []
    queue = list(results)

    def waitpid(pid: int, options: int) -> tuple[int, int]:
        asked.append((pid, options))
        got = queue.pop(0)
        if isinstance(got, type):
            raise got
        return got

    monkeypatch.setattr(os, "waitpid", waitpid)
    return asked


# Covers: gate-speed-3 R28
def test_every_process_is_killed_and_reaped(monkeypatch: pytest.MonkeyPatch) -> None:
    run = _run(1, 2, 3)
    killed: list[tuple[int, int]] = []
    monkeypatch.setattr(
        trace, "_signal", lambda pid, number: killed.append((pid, number))
    )
    clock = _Clock()
    monkeypatch.setattr(trace, "time", clock)
    asked = _waits(
        monkeypatch,
        (4, _stopped(signal.SIGSTOP)),
        (0, 0),
        (1, 0),
        (2, 9),
        ChildProcessError,
    )
    trace._kill_all(run)
    assert killed == [(1, 9), (2, 9), (3, 9), (4, 9)]
    assert list(run.processes) == [3]
    assert asked == [(-1, trace._WALL | os.WNOHANG)] * 5
    assert clock.slept == [0.001]


# Covers: gate-speed-3 R28
def test_reaping_gives_up_after_ten_seconds(monkeypatch: pytest.MonkeyPatch) -> None:
    run = _run(1)
    monkeypatch.setattr(trace, "_signal", lambda pid, number: None)
    clock = _Clock([100.0, 105.0, 109.9, 110.0])
    monkeypatch.setattr(trace, "time", clock)
    asked = _waits(monkeypatch, (0, 0), (0, 0), (0, 0), (0, 0))
    trace._kill_all(run)
    assert len(asked) == 2


# Covers: gate-speed-3 R28
def test_a_process_already_gone_is_no_error(monkeypatch: pytest.MonkeyPatch) -> None:
    def kill(pid: int, number: int) -> None:
        raise ProcessLookupError

    monkeypatch.setattr(os, "kill", kill)
    trace._signal(1, 9)


# Covers: gate-speed-3 R28
def test_a_signal_is_sent_to_the_process(monkeypatch: pytest.MonkeyPatch) -> None:
    sent: list[tuple[int, int]] = []
    monkeypatch.setattr(os, "kill", lambda pid, number: sent.append((pid, number)))
    trace._signal(5, 9)
    assert sent == [(5, 9)]


# Covers: gate-speed-3 R28
def test_a_signal_that_is_refused_is_an_error(monkeypatch: pytest.MonkeyPatch) -> None:
    def kill(pid: int, number: int) -> None:
        raise PermissionError

    monkeypatch.setattr(os, "kill", kill)
    with pytest.raises(PermissionError):
        trace._signal(1, 9)


# Covers: gate-speed-3 R27
def test_the_first_stop_sets_the_options_and_resumes(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    asked = _waits(monkeypatch, (7, _stopped(signal.SIGSTOP)))
    ptraced: list[tuple[int, int, int, int]] = []
    monkeypatch.setattr(
        trace,
        "_ptrace",
        lambda *args: ptraced.append((args[0], args[1], args[2], args[3])),
    )
    trace._first_stop(7)
    assert asked == [(7, trace._WALL | os.WUNTRACED)]
    assert ptraced == [(0x4200, 7, 0, trace._OPTIONS), (24, 7, 0, 0)]


# Covers: gate-speed-3 R28
@pytest.mark.parametrize("result", [(8, _stopped(signal.SIGSTOP)), (7, 0)])
def test_a_first_stop_of_something_else_is_a_trace_error(
    monkeypatch: pytest.MonkeyPatch, result: tuple[int, int]
) -> None:
    _waits(monkeypatch, result)
    with pytest.raises(trace.TraceError) as raised:
        trace._first_stop(7)
    assert str(raised.value) == "cannot trace process 7"


# Covers: gate-speed-3 R28
def test_a_first_stop_that_cannot_be_traced_on_is_a_trace_error(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _waits(monkeypatch, (7, _stopped(signal.SIGSTOP)))

    def refuse(*_args: int) -> None:
        raise OSError(errno.EPERM, "no")

    monkeypatch.setattr(trace, "_ptrace", refuse)
    with pytest.raises(trace.TraceError) as raised:
        trace._first_stop(7)
    assert str(raised.value) == "cannot trace process 7"


# Covers: gate-speed-3 R27
def test_a_change_is_returned_when_one_is_waiting(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setattr(trace, "time", _Clock())
    asked = _waits(monkeypatch, (7, 5))
    assert trace._wait(10.0, lambda: 0) == (7, 5)
    assert asked == [(-1, trace._WALL | os.WNOHANG)]


# Covers: gate-speed-3 R27
def test_the_wait_backs_off_while_nothing_changes(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    clock = _Clock()
    monkeypatch.setattr(trace, "time", clock)
    _waits(monkeypatch, *([(0, 0)] * 9), (7, 5))
    assert trace._wait(10.0, lambda: 0) == (7, 5)
    assert clock.slept == pytest.approx(
        [0, 5e-5, 1e-4, 2e-4, 4e-4, 8e-4, 1.6e-3, 2e-3, 2e-3]
    )


# Covers: gate-speed-3 R28
def test_a_signal_ends_the_wait_before_it_looks(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setattr(trace, "time", _Clock())
    asked = _waits(monkeypatch)
    with pytest.raises(trace.StoppedError) as raised:
        trace._wait(10.0, lambda: 15)
    assert raised.value.number == 15
    assert asked == []


# Covers: gate-speed-3 R28
@pytest.mark.parametrize(("now", "late"), [(9.9, False), (10.0, True), (11.0, True)])
def test_the_wait_times_out_at_its_deadline(
    monkeypatch: pytest.MonkeyPatch, now: float, late: bool
) -> None:
    monkeypatch.setattr(trace, "time", _Clock([now]))
    _waits(monkeypatch, (0, 0), (7, 5))
    if late:
        with pytest.raises(trace.TraceError) as raised:
            trace._wait(10.0, lambda: 0)
        assert str(raised.value) == "timed out"
    else:
        assert trace._wait(10.0, lambda: 0) == (7, 5)


# Covers: gate-speed-3 R27
@pytest.mark.parametrize(
    ("status", "expected"), [(0, 0), (3 << 8, 3), (9, 137), (15, 143)]
)
def test_an_exit_status_is_the_code_or_128_plus_the_signal(
    status: int, expected: int
) -> None:
    assert trace._exit_status(status) == expected


def _loop_with(
    monkeypatch: pytest.MonkeyPatch,
    run: trace._Run,
    waits: list[tuple[int, int]],
    resumed: int = 0,
) -> list[tuple[int, int, int, int]]:
    queue = list(waits)
    seen: list[tuple[float, object]] = []

    def wait(deadline: float, stopped: Callable[[], int]) -> tuple[int, int]:
        seen.append((deadline, stopped))
        return queue.pop(0)

    ptraced: list[tuple[int, int, int, int]] = []
    monkeypatch.setattr(trace, "_wait", wait)
    monkeypatch.setattr(trace, "_stop", lambda r, pid, status: resumed)
    monkeypatch.setattr(trace, "_ptrace", lambda *args: ptraced.append(args))
    return ptraced


# Covers: gate-speed-3 R27
def test_the_loop_runs_until_no_process_is_left_and_keeps_the_roots_status(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(100, 101)
    _loop_with(monkeypatch, run, [(101, 7 << 8), (100, 3 << 8)])
    trace._loop(run, 5.0, lambda: 0)
    assert (run.processes, run.status) == ({}, 3)


# Covers: gate-speed-3 R27
def test_a_root_killed_by_a_signal_is_128_plus_it(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(100)
    _loop_with(monkeypatch, run, [(100, 9)])
    trace._loop(run, 5.0, lambda: 0)
    assert run.status == 137


# Covers: gate-speed-3 R27
def test_a_process_other_than_the_root_that_ends_leaves_the_status_alone(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(100, 101)
    _loop_with(monkeypatch, run, [(101, 9), (100, 0)])
    trace._loop(run, 5.0, lambda: 0)
    assert run.status == 0


# Covers: gate-speed-3 R27
def test_a_stopped_process_is_resumed_with_the_signal_the_stop_gives(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(100)
    ptraced = _loop_with(
        monkeypatch, run, [(100, _stopped(5)), (100, 0)], resumed=signal.SIGUSR1
    )
    trace._loop(run, 5.0, lambda: 0)
    assert ptraced == [(24, 100, 0, signal.SIGUSR1)]


# Covers: gate-speed-3 R28
def test_a_process_that_cannot_be_resumed_is_a_trace_error(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(100)
    _loop_with(monkeypatch, run, [(100, _stopped(5))])

    def refuse(*_args: int) -> None:
        raise OSError(errno.ESRCH, "gone")

    monkeypatch.setattr(trace, "_ptrace", refuse)
    with pytest.raises(trace.TraceError) as raised:
        trace._loop(run, 5.0, lambda: 0)
    assert str(raised.value) == "cannot trace process 100"


# Covers: gate-speed-3 R27
def test_the_loop_waits_with_its_deadline_and_its_signal_check(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    run = _run(100)
    seen: list[tuple[float, Callable[[], int]]] = []

    def wait(deadline: float, stopped: Callable[[], int]) -> tuple[int, int]:
        seen.append((deadline, stopped))
        return 100, 0

    monkeypatch.setattr(trace, "_wait", wait)

    def stopped() -> int:
        return 0

    trace._loop(run, 5.0, stopped)
    assert seen == [(5.0, stopped)]


def _record_with(
    monkeypatch: pytest.MonkeyPatch,
    *,
    first: Callable[[int], None] | None = None,
    loop: Callable[[trace._Run, float, Callable[[], int]], None] | None = None,
) -> dict[str, object]:
    seen: dict[str, object] = {"killed": 0}

    def spawn(program: object, env: object) -> int:
        seen["spawned"] = (list(program), dict(env))  # type: ignore[call-overload]
        return 100

    def kill_all(run: trace._Run) -> None:
        seen["killed"] = int(seen["killed"]) + 1  # type: ignore[call-overload]

    def default_loop(run: trace._Run, deadline: float, stopped: object) -> None:
        seen["run"] = run
        seen["deadline"] = deadline

    monkeypatch.setattr(trace, "_spawn", spawn)
    monkeypatch.setattr(trace, "_namespace", lambda pid: ("/", "mnt:[1]"))
    monkeypatch.setattr(trace, "_first_stop", first or (lambda pid: None))
    monkeypatch.setattr(trace, "_loop", loop or default_loop)
    monkeypatch.setattr(trace, "_kill_all", kill_all)
    monkeypatch.setattr(trace, "time", _Clock([1000.0]))
    return seen


# Covers: gate-speed-3 R27
def test_a_recording_is_the_events_and_the_roots_status(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    def loop(run: trace._Run, deadline: float, stopped: Callable[[], int]) -> None:
        run.events.append(Event(Kind.READ, "/a", True))
        run.status = 4

    seen = _record_with(monkeypatch, loop=loop)
    done = trace.record(
        ["p", "x"], table=_TABLE, env={"A": "1"}, limit_seconds=2.5, stopped=lambda: 0
    )
    assert done == trace.Trace([Event(Kind.READ, "/a", True)], 4)
    assert seen["spawned"] == (["p", "x"], {"A": "1"})
    assert seen["killed"] == 0


# Covers: gate-speed-3 R27
def test_a_run_whose_root_never_ended_has_status_0(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _record_with(monkeypatch)
    done = trace.record(["p"], table=_TABLE, env={}, limit_seconds=1, stopped=lambda: 0)
    assert done.status == 0


# Covers: gate-speed-3 R27
def test_the_run_starts_with_the_root_traced_and_the_limit_as_its_deadline(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    seen = _record_with(monkeypatch)
    trace.record(["p"], table=_TABLE, env={}, limit_seconds=2.5, stopped=lambda: 0)
    run = seen["run"]
    assert isinstance(run, trace._Run)
    assert run.table is _TABLE
    assert run.root_pid == 100
    assert run.mount_ids == ("/", "mnt:[1]")
    assert list(run.processes) == [100]
    assert run.processes[100].started
    assert seen["deadline"] == 1002.5


# Covers: gate-speed-3 R28
@pytest.mark.parametrize("where", ["first", "loop"])
@pytest.mark.parametrize("error", [trace.TraceError("x"), KeyboardInterrupt()])
def test_a_run_that_fails_kills_every_process_and_raises(
    monkeypatch: pytest.MonkeyPatch, where: str, error: BaseException
) -> None:
    def fail(*_args: object) -> None:
        raise error

    seen = _record_with(
        monkeypatch,
        first=fail if where == "first" else None,
        loop=fail if where == "loop" else None,
    )
    with pytest.raises(type(error)):
        trace.record(["p"], table=_TABLE, env={}, limit_seconds=1, stopped=lambda: 0)
    assert seen["killed"] == 1


# Covers: gate-speed-3 R28
def test_the_namespace_of_a_recorder_is_the_one_a_traced_process_must_keep(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    asked: list[int] = []
    _record_with(monkeypatch)

    def namespace(pid: int) -> tuple[str, str]:
        asked.append(pid)
        return "/", "n"

    monkeypatch.setattr(trace, "_namespace", namespace)
    trace.record(["p"], table=_TABLE, env={}, limit_seconds=1, stopped=lambda: 0)
    assert asked == [os.getpid()]
