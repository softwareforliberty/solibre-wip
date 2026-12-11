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


_P = syscalls.PathArg
_R, _E, _S, _W = Kind.READ, Kind.EXEC, Kind.STAT, Kind.WRITE


def _golden() -> dict[str, syscalls.Syscall]:
    """Each call as the kernel's signature says, written out by name."""
    calls = [
        syscalls.Syscall("open", (_P(0, None, _R),), open_flags=1),
        syscalls.Syscall("creat", (_P(0, None, _W),)),
        syscalls.Syscall("openat", (_P(1, 0, _R),), open_flags=2),
        syscalls.Syscall("openat2", (_P(1, 0, _R),), open_flags=2, open_how=True),
        syscalls.Syscall("execve", (_P(0, None, _E),)),
        syscalls.Syscall("execveat", (_P(1, 0, _E),)),
        syscalls.Syscall("getdents", fd=0),
        syscalls.Syscall("getdents64", fd=0),
        syscalls.Syscall("newfstatat", (_P(1, 0, _S),), at_flags=3),
        syscalls.Syscall("statx", (_P(1, 0, _S),), at_flags=2),
        syscalls.Syscall("faccessat", (_P(1, 0, _S),)),
        syscalls.Syscall("faccessat2", (_P(1, 0, _S),), at_flags=3),
        syscalls.Syscall("readlinkat", (_P(1, 0, _S),), follow=False),
        syscalls.Syscall("inotify_add_watch", (_P(1, None, _S),)),
        syscalls.Syscall("rename", (_P(0, None, _W), _P(1, None, _W))),
        syscalls.Syscall("link", (_P(0, None, _S), _P(1, None, _W))),
        syscalls.Syscall("symlink", (_P(1, None, _W),)),
        syscalls.Syscall("symlinkat", (_P(2, 1, _W),)),
        syscalls.Syscall("renameat", (_P(1, 0, _W), _P(3, 2, _W))),
        syscalls.Syscall("renameat2", (_P(1, 0, _W), _P(3, 2, _W))),
        syscalls.Syscall("linkat", (_P(1, 0, _S), _P(3, 2, _W))),
        syscalls.Syscall("unshare", root=True),
        syscalls.Syscall("setns", root=True),
        syscalls.Syscall("move_mount", root=True, mounts=True),
        syscalls.Syscall("chroot", (_P(0, None, _S),), root=True),
        syscalls.Syscall("pivot_root", (_P(0, None, _S),), root=True),
        syscalls.Syscall("mount", (_P(1, None, _S),), root=True, mounts=True),
        syscalls.Syscall("umount2", (_P(0, None, _S),), root=True, mounts=True),
    ]
    for name in ("stat", "access", "statfs", "chdir", "getxattr", "listxattr"):
        calls.append(syscalls.Syscall(name, (_P(0, None, _S),)))
    for name in ("lstat", "readlink", "lgetxattr", "llistxattr"):
        calls.append(syscalls.Syscall(name, (_P(0, None, _S),), follow=False))
    writing = (
        "truncate mkdir rmdir unlink chmod chown lchown mknod utime utimes "
        "setxattr lsetxattr removexattr lremovexattr"
    )
    for name in writing.split():
        calls.append(syscalls.Syscall(name, (_P(0, None, _W),)))
    at_writing = "mkdirat mknodat unlinkat fchmodat fchownat utimensat futimesat"
    for name in at_writing.split():
        calls.append(syscalls.Syscall(name, (_P(1, 0, _W),)))
    return {call.name: call for call in calls}


# Covers: gate-speed-3 R27
@pytest.mark.parametrize("machine", ["aarch64", "x86_64"])
def test_every_call_of_a_table_is_described_as_its_signature_says(
    machine: str,
) -> None:
    golden = _golden()
    found = {c.name: c for c in syscalls.table_for(machine).calls.values()}
    assert found == {name: golden[name] for name in found}


# Covers: gate-speed-3 R27
def test_every_described_call_is_in_a_table() -> None:
    present = {
        call.name
        for machine in ("aarch64", "x86_64")
        for call in syscalls.table_for(machine).calls.values()
    }
    assert present == set(_golden())


# Covers: gate-speed-3 R27
def test_a_table_knows_its_machine_and_its_audit_architecture() -> None:
    x86_64 = syscalls.table_for("x86_64")
    aarch64 = syscalls.table_for("aarch64")
    assert (x86_64.machine, x86_64.audit_arch) == ("x86_64", 0xC000003E)
    assert (aarch64.machine, aarch64.audit_arch) == ("aarch64", 0xC00000B7)
    assert syscalls.table_for("arm64") is aarch64


# Covers: gate-speed-3 R27
def test_openat2_is_given_the_address_of_its_open_how() -> None:
    seen = []

    def read_how(address: int) -> int:
        seen.append(address)
        return 0

    call = _call("aarch64", "openat2")
    syscalls.requests(call, (3, 0x1000, 0x2000, 24, 0, 0), read_how)
    assert seen == [0x2000]


# Covers: gate-speed-3 R27
def test_a_request_keeps_the_calls_folder_and_path_arguments() -> None:
    requests = syscalls.requests(
        _call("aarch64", "renameat"), (5, 0x1000, 6, 0x2000, 0, 0), _no_how
    )
    assert requests == [
        syscalls.Request(Kind.WRITE, 0x1000, 5),
        syscalls.Request(Kind.WRITE, 0x2000, 6),
    ]
