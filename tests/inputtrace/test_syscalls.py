"""The syscall tables, checked against the image's headers."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

from tools.inputtrace import syscalls
from tools.inputtrace.inputs import Kind

_X86_HEADER = Path("/usr/x86_64-linux-gnu/include/asm/unistd_64.h")
_DEFINE = re.compile(r"^#define\s+(\w+)\s+(\S+)\s*$", re.MULTILINE)


def _numbers_of(text: str) -> dict[str, int]:
    """Read the `__NR_` macros of a header's text, following a name to its value."""
    defined = dict(_DEFINE.findall(text))

    def value(name: str) -> int | None:
        seen = 0
        while name in defined and seen < 5:
            name = defined[name]
            seen += 1
        return int(name) if name.isdigit() else None

    found = {}
    for name in defined:
        number = value(name)
        if name.startswith("__NR_") and number is not None:
            found[name.removeprefix("__NR_")] = number
    return found


def _native_numbers() -> dict[str, int]:
    out = subprocess.run(  # noqa: S603 - a fixed compiler command
        [
            shutil.which("cc") or "cc",
            "-dM",
            "-E",
            "-include",
            "asm/unistd.h",
            "-xc",
            "/dev/null",
        ],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    return _numbers_of(out)


def _header_numbers(machine: str) -> dict[str, int]:
    native = os.uname().machine
    if machine == native:
        return _native_numbers()
    if machine == "x86_64" and _X86_HEADER.exists():
        return _numbers_of(_X86_HEADER.read_text())
    pytest.skip(f"no {machine} header in this image")


# Covers: gate-speed-3 R27
@pytest.mark.parametrize("machine", ["aarch64", "x86_64"])
def test_every_number_is_the_headers_number_of_its_name(machine: str) -> None:
    header = _header_numbers(machine)
    table = syscalls.table_for(machine)
    wrong = {
        name: (number, header.get(name))
        for number, call in table.calls.items()
        for name in [call.name]
        if header.get(name) != number
    }
    assert wrong == {}


# Covers: gate-speed-3 R27
@pytest.mark.parametrize("machine", ["aarch64", "x86_64"])
def test_every_open_stat_exec_and_list_call_of_the_header_is_in_the_table(
    machine: str,
) -> None:
    header = _header_numbers(machine)
    table = syscalls.table_for(machine)
    needed = {
        "open",
        "openat",
        "openat2",
        "creat",
        "execve",
        "execveat",
        "getdents",
        "getdents64",
        "stat",
        "lstat",
        "newfstatat",
        "statx",
        "access",
        "faccessat",
        "faccessat2",
        "readlink",
        "readlinkat",
    }
    present = {call.name for call in table.calls.values()}
    assert (needed & header.keys()) - present == set()


# Covers: gate-speed-3 R27
def test_aarch64_has_no_old_calls_and_x86_64_has_both() -> None:
    aarch64 = {c.name for c in syscalls.table_for("aarch64").calls.values()}
    x86_64 = {c.name for c in syscalls.table_for("x86_64").calls.values()}
    assert "open" not in aarch64
    assert {"open", "openat", "stat", "lstat", "access", "readlink"} <= x86_64


# Covers: gate-speed-3 R28
def test_a_machine_without_a_table_is_named() -> None:
    with pytest.raises(syscalls.NoTableError, match="no syscall table for riscv64"):
        syscalls.table_for("riscv64")


def _call(machine: str, name: str) -> syscalls.Syscall:
    table = syscalls.table_for(machine)
    return next(c for c in table.calls.values() if c.name == name)


def _no_how(_pointer: int) -> int:
    raise AssertionError("no open_how to read")


# Covers: gate-speed-3 R27
def test_openat_for_reading_is_a_read_of_a_path_below_its_folder() -> None:
    call = _call("aarch64", "openat")
    [request] = syscalls.requests(
        call, (-100 & 0xFFFFFFFF, 0x1000, 0, 0, 0, 0), _no_how
    )
    assert request == syscalls.Request(Kind.READ, 0x1000, -100, follow=True)


# Covers: gate-speed-3 R15
@pytest.mark.parametrize("flags", [1, 2, 0o100, 0o1000, 0o2000, 0o20200000])
def test_openat_that_may_write_is_a_write(flags: int) -> None:
    call = _call("aarch64", "openat")
    [request] = syscalls.requests(call, (3, 0x1000, flags, 0, 0, 0), _no_how)
    assert request.kind is Kind.WRITE


# Covers: gate-speed-3 R27
def test_openat2_reads_its_flags_from_the_open_how() -> None:
    call = _call("aarch64", "openat2")
    [write] = syscalls.requests(call, (3, 0x1000, 0x2000, 24, 0, 0), lambda p: 0o101)
    [read] = syscalls.requests(call, (3, 0x1000, 0x2000, 24, 0, 0), lambda p: 0)
    assert (write.kind, read.kind) == (Kind.WRITE, Kind.READ)


# Covers: gate-speed-3 R30
def test_a_stat_follows_links_unless_asked_not_to() -> None:
    call = _call("aarch64", "newfstatat")
    [followed] = syscalls.requests(call, (3, 0x1000, 0, 0, 0, 0), _no_how)
    [not_followed] = syscalls.requests(call, (3, 0x1000, 0, 0x100, 0, 0), _no_how)
    assert (followed.follow, not_followed.follow) == (True, False)


# Covers: gate-speed-3 R30
def test_lstat_and_readlink_do_not_follow() -> None:
    for name in ("lstat", "readlink"):
        [request] = syscalls.requests(
            _call("x86_64", name), (0x1000, 0, 0, 0, 0, 0), _no_how
        )
        assert (request.kind, request.follow) == (Kind.STAT, False)


# Covers: gate-speed-3 R27
def test_a_call_with_no_folder_argument_is_relative_to_the_working_folder() -> None:
    [request] = syscalls.requests(
        _call("x86_64", "open"), (0x1000, 0, 0, 0, 0, 0), _no_how
    )
    assert request.dirfd is None


# Covers: gate-speed-3 R27
def test_getdents64_lists_the_folder_its_descriptor_names() -> None:
    [request] = syscalls.requests(
        _call("aarch64", "getdents64"), (7, 0, 0, 0, 0, 0), _no_how
    )
    assert (request.kind, request.fd) == (Kind.LIST, 7)


# Covers: gate-speed-3 R15
def test_rename_writes_both_its_paths_and_link_writes_only_the_new_one() -> None:
    rename = syscalls.requests(
        _call("x86_64", "rename"), (0x1000, 0x2000, 0, 0, 0, 0), _no_how
    )
    link = syscalls.requests(
        _call("x86_64", "link"), (0x1000, 0x2000, 0, 0, 0, 0), _no_how
    )
    assert [r.kind for r in rename] == [Kind.WRITE, Kind.WRITE]
    assert [r.kind for r in link] == [Kind.STAT, Kind.WRITE]


# Covers: gate-speed-3 R27
def test_execve_is_an_exec() -> None:
    [request] = syscalls.requests(
        _call("aarch64", "execve"), (0x1000, 0, 0, 0, 0, 0), _no_how
    )
    assert request.kind is Kind.EXEC


# Covers: gate-speed-3 R28
def test_the_calls_that_change_the_root_or_mounts_are_marked() -> None:
    names = {"chroot", "pivot_root", "unshare", "setns", "mount", "umount2"}
    marked = {c.name for c in syscalls.table_for("aarch64").calls.values() if c.root}
    assert names <= marked


# Covers: gate-speed-3 R27
@pytest.mark.parametrize("machine", ["aarch64", "x86_64"])
def test_inotify_add_watch_names_a_path_with_no_folder_descriptor(
    machine: str,
) -> None:
    call = _call(machine, "inotify_add_watch")
    [request] = syscalls.requests(call, (7, 0x1000, 0, 0, 0, 0), _no_how)
    assert request.kind is Kind.STAT
    assert request.path == 0x1000
    assert request.dirfd is None


# Covers: gate-speed-3 R27
def test_aarch64_renameat_writes_both_its_paths() -> None:
    call = _call("aarch64", "renameat")
    requests = syscalls.requests(call, (-100, 0x1000, -100, 0x2000, 0, 0), _no_how)
    assert [r.kind for r in requests] == [Kind.WRITE, Kind.WRITE]
