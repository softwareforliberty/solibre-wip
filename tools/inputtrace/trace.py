"""Run a program under ptrace and record the paths its syscalls name.

This is the recorder's edge to the kernel. Every process the program starts
is followed, at each syscall of the table: the arguments come from the
syscall stop, a path's text from the process's memory, and a relative path is
joined to the folder its descriptor or the working folder links to in
`/proc/<pid>/`. Whether the call worked is known at its exit stop. Anything
the recorder can't be sure of ends the run with a `TraceError`, since a path
missed is an input missed.
"""

from __future__ import annotations

import ctypes
import errno
import os
import signal
import struct
import time
from collections.abc import Callable, Mapping, Sequence
from dataclasses import dataclass, field

from tools.inputtrace.inputs import Event, Kind
from tools.inputtrace.syscalls import Request, Syscall, Table, requests

_PTRACE_TRACEME = 0
_PTRACE_SYSCALL = 24
_PTRACE_SETOPTIONS = 0x4200
_PTRACE_GETEVENTMSG = 0x4201
_PTRACE_GET_SYSCALL_INFO = 0x420E

_O_TRACESYSGOOD = 1
_O_TRACEFORK = 1 << 1
_O_TRACEVFORK = 1 << 2
_O_TRACECLONE = 1 << 3
_O_TRACEEXEC = 1 << 4
_O_EXITKILL = 1 << 20
_OPTIONS = (
    _O_TRACESYSGOOD
    | _O_TRACEFORK
    | _O_TRACEVFORK
    | _O_TRACECLONE
    | _O_TRACEEXEC
    | _O_EXITKILL
)

_EVENT_FORK, _EVENT_VFORK, _EVENT_CLONE = 1, 2, 3
_SYSCALL_STOP = signal.SIGTRAP | 0x80
_ENTRY, _EXIT = 1, 2
_WALL = 0x40000000
_AT_FDCWD = -100
_PATH_MAX = 4096
_PAGE = 4096
_REAP_SECONDS = 10.0

_libc = ctypes.CDLL(None, use_errno=True)
_libc.ptrace.argtypes = [ctypes.c_long, ctypes.c_long, ctypes.c_void_p, ctypes.c_void_p]
_libc.ptrace.restype = ctypes.c_long
_libc.process_vm_readv.argtypes = [
    ctypes.c_int,
    ctypes.c_void_p,
    ctypes.c_ulong,
    ctypes.c_void_p,
    ctypes.c_ulong,
    ctypes.c_ulong,
]
_libc.process_vm_readv.restype = ctypes.c_ssize_t


class TraceError(Exception):
    """A run whose inputs can't be known; the message says why."""


class StoppedError(Exception):
    """A run ended by the signal its message names the number of."""

    def __init__(self, number: int) -> None:
        """Keep the signal's number."""
        super().__init__(f"signal {number}")
        self.number = number


@dataclass(frozen=True)
class Trace:
    """What a run recorded.

    Attributes:
        events: Each call of the table that any process made, in order.
        status: The program's exit status, or 128 plus the signal that
            killed it.
    """

    events: list[Event]
    status: int


@dataclass
class _Process:
    """A traced process, and the call it is in."""

    pending: list[tuple[Kind, str, bool]] | None = None
    call: Syscall | None = None
    started: bool = False


@dataclass
class _Run:
    """The state of one run."""

    table: Table
    root_pid: int
    mount_ids: tuple[str, str]
    processes: dict[int, _Process] = field(default_factory=dict)
    events: list[Event] = field(default_factory=list)
    status: int | None = None


class _Iovec(ctypes.Structure):
    _fields_ = (("base", ctypes.c_void_p), ("length", ctypes.c_size_t))


def _ptrace(request: int, pid: int, addr: int = 0, data: int = 0) -> None:
    ctypes.set_errno(0)
    result = _libc.ptrace(request, pid, addr, data)
    if result == -1 and ctypes.get_errno() != 0:
        raise OSError(ctypes.get_errno(), os.strerror(ctypes.get_errno()))


def _read_memory(pid: int, address: int, length: int) -> bytes:
    buffer = ctypes.create_string_buffer(length)
    local = _Iovec(ctypes.cast(buffer, ctypes.c_void_p), length)
    remote = _Iovec(address, length)
    count = _libc.process_vm_readv(
        pid, ctypes.byref(local), 1, ctypes.byref(remote), 1, 0
    )
    if count < 0:
        code = ctypes.get_errno()
        raise OSError(code, os.strerror(code))
    return buffer.raw[:count]


def _read_string(pid: int, address: int) -> bytes:
    """Read a NUL-ended string, a page at a time so no read crosses into a gap."""
    found = b""
    while len(found) <= _PATH_MAX:
        chunk = _read_memory(pid, address, _PAGE - address % _PAGE)
        end = chunk.find(b"\0")
        if end >= 0:
            return found + chunk[:end]
        found += chunk
        address += len(chunk)
    raise OSError(errno.ENAMETOOLONG, "path too long")


def _syscall_info(pid: int) -> tuple[int, int, int, tuple[int, ...], int]:
    """Get a syscall stop's operation, architecture, number, arguments, result."""
    buffer = ctypes.create_string_buffer(88)
    result = _libc.ptrace(_PTRACE_GET_SYSCALL_INFO, pid, 88, ctypes.addressof(buffer))
    if result < 0:
        raise OSError(ctypes.get_errno(), "cannot get the syscall's information")
    op, arch = struct.unpack_from("<B3xI", buffer.raw, 0)
    number, *args = struct.unpack_from("<7Q", buffer.raw, 24)
    (rval,) = struct.unpack_from("<q", buffer.raw, 24)
    return op, arch, number, tuple(args), rval


def _link(pid: int, name: str) -> str:
    return os.readlink(f"/proc/{pid}/{name}")


def _resolve(pid: int, request: Request) -> list[str]:
    """Find the absolute paths a request names, as the process sees them."""
    if request.path is None:
        assert request.fd is not None  # noqa: S101 # A listing names a descriptor.
        return [_descriptor_path(pid, request.fd)]
    try:
        raw = _read_string(pid, request.path).decode("utf-8", "surrogateescape")
    except OSError as err:
        if err.errno in (errno.EPERM, errno.EACCES):
            raise TraceError(f"cannot trace process {pid}") from err
        raise TraceError(f"cannot read a path of process {pid}") from err
    if raw.startswith("/"):
        return [raw]
    base = _base(pid, request.dirfd)
    if not base.startswith("/"):
        return []
    return [os.path.join(base, raw) if raw else base]


def _descriptor_path(pid: int, fd: int) -> str:
    try:
        return _link(pid, f"fd/{fd}")
    except OSError as err:
        raise TraceError(f"cannot resolve descriptor {fd} of process {pid}") from err


def _base(pid: int, dirfd: int | None) -> str:
    if dirfd is not None and dirfd != _AT_FDCWD:
        return _descriptor_path(pid, dirfd)
    try:
        return _link(pid, "cwd")
    except OSError as err:
        raise TraceError(f"cannot resolve the working folder of process {pid}") from err


def _how_flags(pid: int) -> Callable[[int], int]:
    def read(address: int) -> int:
        try:
            (flags,) = struct.unpack("<Q", _read_memory(pid, address, 8))
        except (OSError, struct.error) as err:
            raise TraceError(f"cannot read a path of process {pid}") from err
        return int(flags)

    return read


def _enter(run: _Run, pid: int, number: int, args: tuple[int, ...]) -> None:
    process = run.processes[pid]
    call = run.table.calls.get(number)
    process.call = call
    process.pending = None
    if call is None:
        return
    pending = []
    for request in requests(call, args, _how_flags(pid)):
        for path in _resolve(pid, request):
            pending.append((request.kind, path, request.follow))
    process.pending = pending


def _leave(run: _Run, pid: int, rval: int) -> None:
    process = run.processes[pid]
    ok = not -4096 < rval < 0
    for kind, path, follow in process.pending or []:
        run.events.append(Event(kind, path, ok, follow))
    call = process.call
    process.pending = None
    process.call = None
    if call is not None and call.root and ok:
        _check_root(run, pid, mounts=call.mounts)


def _namespace(pid: int) -> tuple[str, str]:
    try:
        return _link(pid, "root"), _link(pid, "ns/mnt")
    except OSError as err:
        raise TraceError(f"cannot trace process {pid}") from err


def _check_root(run: _Run, pid: int, *, mounts: bool = False) -> None:
    if mounts or _namespace(pid) != run.mount_ids:
        raise TraceError(f"process {pid} changed its root or mounts")


def _stop(run: _Run, pid: int, status: int) -> int:
    """Handle one stop of a process, and return the signal to resume it with."""
    process = run.processes.setdefault(pid, _Process())
    stopped_by = os.WSTOPSIG(status)
    event = status >> 16
    if not process.started:
        # A process the run started, stopped for the first time.
        process.started = True
        _check_root(run, pid)
        return 0 if stopped_by == signal.SIGSTOP else stopped_by
    if stopped_by == _SYSCALL_STOP:
        op, arch, number, args, rval = _syscall_info(pid)
        if arch != run.table.audit_arch:
            raise TraceError(f"no syscall table for architecture {arch:#x}")
        if op == _ENTRY:
            _enter(run, pid, number, args)
        elif op == _EXIT:
            _leave(run, pid, rval)
        return 0
    if event in (_EVENT_FORK, _EVENT_VFORK, _EVENT_CLONE):
        message = ctypes.c_ulong()
        _ptrace(_PTRACE_GETEVENTMSG, pid, 0, ctypes.addressof(message))
        run.processes.setdefault(message.value, _Process())
        return 0
    if stopped_by == signal.SIGTRAP:
        return 0
    return stopped_by


def _kill_all(run: _Run) -> None:
    """Kill every process of the run and reap them all."""
    deadline = time.monotonic() + _REAP_SECONDS
    for pid in run.processes:
        _signal(pid, signal.SIGKILL)
    while time.monotonic() < deadline:
        try:
            pid, status = os.waitpid(-1, _WALL | os.WNOHANG)
        except ChildProcessError:
            return
        if pid == 0:
            time.sleep(0.001)
            continue
        if os.WIFSTOPPED(status):
            _signal(pid, signal.SIGKILL)
        else:
            run.processes.pop(pid, None)


def _signal(pid: int, number: int) -> None:
    try:
        os.kill(pid, number)
    except ProcessLookupError:
        return


def _spawn(program: Sequence[str], env: Mapping[str, str]) -> int:
    pid = os.fork()
    if pid:
        return pid
    try:
        _ptrace(_PTRACE_TRACEME, 0)
        os.dup2(2, 1)
        os.kill(os.getpid(), signal.SIGSTOP)
        os.execvpe(program[0], list(program), dict(env))  # noqa: S606
    except OSError:
        os._exit(127)
    os._exit(127)


def _first_stop(pid: int) -> None:
    """Wait for the program's process to stop itself, then trace it on."""
    waited, status = os.waitpid(pid, _WALL | os.WUNTRACED)
    if waited != pid or not os.WIFSTOPPED(status):
        raise TraceError(f"cannot trace process {pid}")
    try:
        _ptrace(_PTRACE_SETOPTIONS, pid, 0, _OPTIONS)
        _ptrace(_PTRACE_SYSCALL, pid, 0, 0)
    except OSError as err:
        raise TraceError(f"cannot trace process {pid}") from err


def _wait(deadline: float, stopped: Callable[[], int]) -> tuple[int, int]:
    """Wait for any traced process to change, up to the deadline.

    The wait polls, as a handler can only record a signal and a blocking wait
    would not return for it. It starts quickly, so a busy program isn't
    slowed, and backs off while the program computes.
    """
    pause = 0.0
    while True:
        number = stopped()
        if number:
            raise StoppedError(number)
        pid, status = os.waitpid(-1, _WALL | os.WNOHANG)
        if pid:
            return pid, status
        if time.monotonic() >= deadline:
            raise TraceError("timed out")
        time.sleep(pause)
        pause = min(max(pause * 2, 0.00005), 0.002)


def _exit_status(status: int) -> int:
    if os.WIFSIGNALED(status):
        return 128 + os.WTERMSIG(status)
    return os.WEXITSTATUS(status)


def _loop(run: _Run, deadline: float, stopped: Callable[[], int]) -> None:
    while run.processes:
        pid, status = _wait(deadline, stopped)
        if os.WIFEXITED(status) or os.WIFSIGNALED(status):
            run.processes.pop(pid, None)
            if pid == run.root_pid:
                run.status = _exit_status(status)
            continue
        signal_to_send = _stop(run, pid, status)
        try:
            _ptrace(_PTRACE_SYSCALL, pid, 0, signal_to_send)
        except OSError as err:
            raise TraceError(f"cannot trace process {pid}") from err


def record(
    program: Sequence[str],
    *,
    table: Table,
    env: Mapping[str, str],
    limit_seconds: float,
    stopped: Callable[[], int],
) -> Trace:
    """Run a program and every process it starts, and record their calls.

    Args:
        program: The program and its arguments.
        table: The syscalls to read.
        env: The environment of the program.
        limit_seconds: How long the run may take, in all.
        stopped: Gives the number of a signal that asks the run to end, or 0.

    Returns:
        The calls that named paths, and the program's status.

    Raises:
        TraceError: If the inputs can't be known, such as when the run takes
            too long or a path can't be read. No process is left.
        StoppedError: If `stopped` gave a signal. No process is left.
    """
    deadline = time.monotonic() + limit_seconds
    pid = _spawn(program, env)
    run = _Run(table, pid, _namespace(os.getpid()), {pid: _Process(started=True)})
    try:
        _first_stop(pid)
        _loop(run, deadline, stopped)
    except BaseException:
        _kill_all(run)
        raise
    return Trace(run.events, run.status if run.status is not None else 0)
