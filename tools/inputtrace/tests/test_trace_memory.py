"""The recorder's reads of a traced process, with the kernel's calls replaced."""

from __future__ import annotations

import ctypes
import errno
import os
import struct
from collections.abc import Callable
from pathlib import Path

import pytest

from tools.inputtrace import trace

_BASE = 0x10000


class _Libc:
    """A stand-in for the C library's `ptrace`, which keeps what it was given."""

    def __init__(
        self,
        result: int = 0,
        error: int = 0,
        write: Callable[[int], None] | None = None,
    ) -> None:
        self.result = result
        self.error = error
        self.write = write
        self.calls: list[tuple[int, int, int, int]] = []

    def ptrace(self, request: int, pid: int, addr: int, data: int) -> int:
        self.calls.append((request, pid, addr, data))
        if self.write is not None:
            self.write(data)
        ctypes.set_errno(self.error)
        return self.result


class _Memory:
    """A stand-in for `trace._read_memory` over a blob placed at an address."""

    def __init__(self, blob: bytes) -> None:
        self.blob = blob
        self.reads: list[tuple[int, int, int]] = []

    def __call__(self, pid: int, address: int, length: int) -> bytes:
        self.reads.append((pid, address, length))
        offset = address - _BASE
        if not 0 <= offset < len(self.blob):
            raise OSError(errno.EFAULT, "bad address")
        return self.blob[offset : offset + length]


def _use(monkeypatch: pytest.MonkeyPatch, libc: _Libc) -> _Libc:
    monkeypatch.setattr(trace, "_libc", libc)
    return libc


# Covers: gate-speed-3 R27
def test_the_constants_are_the_kernels(monkeypatch: pytest.MonkeyPatch) -> None:
    assert trace._OPTIONS == 1 | 2 | 4 | 8 | 16 | 1 << 20
    assert (trace._PTRACE_TRACEME, trace._PTRACE_SYSCALL) == (0, 24)
    assert trace._PTRACE_SETOPTIONS == 0x4200
    assert trace._PTRACE_GETEVENTMSG == 0x4201
    assert trace._PTRACE_GET_SYSCALL_INFO == 0x420E
    assert trace._SYSCALL_STOP == 0x85
    assert trace._WALL == 0x40000000
    assert (trace._ENTRY, trace._EXIT) == (1, 2)


# Covers: gate-speed-3 R28
def test_a_stop_by_a_signal_names_its_number() -> None:
    err = trace.StoppedError(15)
    assert err.number == 15
    assert str(err) == "signal 15"


# Covers: gate-speed-3 R27
def test_ptrace_passes_its_four_arguments(monkeypatch: pytest.MonkeyPatch) -> None:
    libc = _use(monkeypatch, _Libc())
    trace._ptrace(5, 6, 7, 8)
    assert libc.calls == [(5, 6, 7, 8)]


# Covers: gate-speed-3 R27
def test_ptrace_defaults_its_address_and_data_to_zero(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    libc = _use(monkeypatch, _Libc())
    trace._ptrace(5, 6)
    assert libc.calls == [(5, 6, 0, 0)]


# Covers: gate-speed-3 R28
def test_a_failed_ptrace_raises_the_os_error(monkeypatch: pytest.MonkeyPatch) -> None:
    _use(monkeypatch, _Libc(result=-1, error=errno.ESRCH))
    with pytest.raises(OSError, match="No such process") as raised:
        trace._ptrace(1, 2)
    assert raised.value.errno == errno.ESRCH


# Covers: gate-speed-3 R27
def test_a_minus_one_with_no_error_is_a_result_not_a_failure(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _use(monkeypatch, _Libc(result=-1, error=0))
    ctypes.set_errno(errno.EPERM)
    trace._ptrace(1, 2)


# Covers: gate-speed-3 R27
def test_an_error_left_over_with_a_good_result_is_no_failure(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _use(monkeypatch, _Libc(result=0, error=errno.EPERM))
    trace._ptrace(1, 2)


# Covers: gate-speed-3 R27
def test_memory_of_this_process_is_read() -> None:
    buffer = ctypes.create_string_buffer(b"hello world")
    address = ctypes.addressof(buffer)
    assert trace._read_memory(os.getpid(), address, 5) == b"hello"
    assert trace._read_memory(os.getpid(), address + 6, 5) == b"world"


# Covers: gate-speed-3 R28
def test_memory_that_is_not_mapped_is_an_os_error() -> None:
    with pytest.raises(OSError, match="Bad address") as raised:
        trace._read_memory(os.getpid(), 8, 8)
    assert raised.value.errno == errno.EFAULT


# Covers: gate-speed-3 R27
def test_a_read_that_reaches_unmapped_memory_returns_what_was_read() -> None:
    libc = ctypes.CDLL(None, use_errno=True)
    libc.mmap.restype = ctypes.c_void_p
    libc.mmap.argtypes = (
        ctypes.c_void_p,
        ctypes.c_size_t,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_long,
    )
    start = libc.mmap(None, 8192, 3, 0x22, -1, 0)
    assert start
    libc.munmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    libc.munmap(start + 4096, 4096)
    ctypes.memmove(start + 4090, b"abcdef", 6)
    try:
        assert trace._read_memory(os.getpid(), start + 4090, 20) == b"abcdef"
    finally:
        libc.munmap(start, 4096)


# Covers: gate-speed-3 R27
def test_a_string_is_read_to_its_end(monkeypatch: pytest.MonkeyPatch) -> None:
    memory = _Memory(b"abc\0rest")
    monkeypatch.setattr(trace, "_read_memory", memory)
    assert trace._read_string(7, _BASE) == b"abc"
    assert memory.reads == [(7, _BASE, 4096)]


# Covers: gate-speed-3 R27
def test_a_string_is_read_a_page_at_a_time(monkeypatch: pytest.MonkeyPatch) -> None:
    blob = bytes(4090) + b"abcdefghij\0"
    memory = _Memory(blob)
    monkeypatch.setattr(trace, "_read_memory", memory)
    assert trace._read_string(7, _BASE + 4090) == b"abcdefghij"
    assert memory.reads == [(7, _BASE + 4090, 6), (7, _BASE + 4096, 4096)]


# Covers: gate-speed-3 R28
def test_a_string_with_no_end_is_too_long(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(trace, "_read_memory", _Memory(b"a" * 20000))
    with pytest.raises(OSError, match="path too long") as raised:
        trace._read_string(7, _BASE)
    assert raised.value.errno == errno.ENAMETOOLONG


# Covers: gate-speed-3 R27
def test_a_path_of_the_longest_length_is_read(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(trace, "_read_memory", _Memory(b"a" * 4096 + b"\0"))
    assert trace._read_string(7, _BASE) == b"a" * 4096


def _syscall_stop(op: int, arch: int, words: tuple[int, ...]) -> Callable[[int], None]:
    raw = struct.pack("<B3xI", op, arch).ljust(24, b"\0") + struct.pack("<7Q", *words)

    def write(address: int) -> None:
        ctypes.memmove(address, raw, len(raw))

    return write


# Covers: gate-speed-3 R27
def test_a_syscall_stop_gives_its_operation_arguments_and_result(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    words = (257, 1, 2, 3, 4, 5, 6)
    libc = _use(monkeypatch, _Libc(write=_syscall_stop(1, 0xC00000B7, words)))
    assert trace._syscall_info(42) == (1, 0xC00000B7, 257, (1, 2, 3, 4, 5, 6), 257)
    [(request, pid, size, _buffer)] = libc.calls
    assert (request, pid, size) == (0x420E, 42, 88)


# Covers: gate-speed-3 R27
def test_an_exit_stops_result_is_signed(monkeypatch: pytest.MonkeyPatch) -> None:
    words = ((1 << 64) - 2, 0, 0, 0, 0, 0, 0)
    _use(monkeypatch, _Libc(write=_syscall_stop(2, 0xC000003E, words)))
    op, arch, _number, _args, rval = trace._syscall_info(42)
    assert (op, arch, rval) == (2, 0xC000003E, -2)


# Covers: gate-speed-3 R28
def test_a_syscall_stop_that_cannot_be_read_is_an_os_error(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    _use(monkeypatch, _Libc(result=-1, error=errno.ESRCH))
    with pytest.raises(OSError, match="cannot get the syscall's information") as err:
        trace._syscall_info(42)
    assert err.value.errno == errno.ESRCH


# Covers: gate-speed-3 R27
def test_a_link_of_a_process_is_read_from_proc(monkeypatch: pytest.MonkeyPatch) -> None:
    seen = []

    def readlink(path: str) -> str:
        seen.append(path)
        return "/target"

    monkeypatch.setattr(os, "readlink", readlink)
    assert trace._link(42, "cwd") == "/target"
    assert seen == ["/proc/42/cwd"]


# Covers: gate-speed-3 R27
def test_this_processs_own_working_folder_is_its_link(tmp_path: Path) -> None:
    here = Path.cwd()
    os.chdir(tmp_path)
    try:
        assert trace._link(os.getpid(), "cwd") == str(tmp_path.resolve())
    finally:
        os.chdir(here)


def _how(monkeypatch: pytest.MonkeyPatch, blob: bytes) -> _Memory:
    memory = _Memory(blob)
    monkeypatch.setattr(trace, "_read_memory", memory)
    return memory


# Covers: gate-speed-3 R27
def test_the_flags_of_an_open_how_are_its_first_word(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    memory = _how(monkeypatch, struct.pack("<Q", 0o101) + bytes(16))
    assert trace._how_flags(9)(_BASE) == 0o101
    assert memory.reads == [(9, _BASE, 8)]


# Covers: gate-speed-3 R28
@pytest.mark.parametrize("blob", [b"", b"\0\0\0"])
def test_flags_that_cannot_be_read_are_a_trace_error(
    monkeypatch: pytest.MonkeyPatch, blob: bytes
) -> None:
    _how(monkeypatch, blob)
    address = _BASE if blob else _BASE + 99999
    reader = trace._how_flags(9)
    with pytest.raises(trace.TraceError) as raised:
        reader(address)
    assert str(raised.value) == "cannot read a path of process 9"
