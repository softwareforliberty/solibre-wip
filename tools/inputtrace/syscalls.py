"""The syscalls the recorder reads, and what each does to its paths.

A call is described once, by name, as the arguments of its kernel
signature: which argument holds a path, which the folder the path is
relative to, and which the flags that decide whether it writes or follows a
link. Each architecture's module then only numbers the names it has.
"""

from __future__ import annotations

from collections.abc import Callable, Mapping, Sequence
from dataclasses import dataclass, replace

from tools.inputtrace import syscalls_aarch64, syscalls_x86_64
from tools.inputtrace.inputs import Kind

_AT_SYMLINK_NOFOLLOW = 0x100
_WRITING_OPEN_FLAGS = 0o3 | 0o100 | 0o1000 | 0o2000 | 0o20000000
_WRITE_ACCESS_MASK = 0o3


class NoTableError(Exception):
    """A machine the recorder has no syscall table for."""

    def __init__(self, machine: str) -> None:
        """Name the machine."""
        super().__init__(f"no syscall table for {machine}")


@dataclass(frozen=True)
class PathArg:
    """A path a call names.

    Attributes:
        path: The position of the argument holding the path's address.
        dirfd: The position of the argument holding the descriptor of the
            folder the path is relative to, or None when the call has none
            and uses the working folder.
        kind: What the call does to the path.
    """

    path: int
    dirfd: int | None
    kind: Kind


@dataclass(frozen=True)
class Syscall:
    """A syscall the recorder reads.

    Attributes:
        name: The kernel's name for it.
        paths: The paths it names.
        fd: The position of the descriptor of a folder it lists.
        open_flags: The position of an open's flags, or of the address of
            the structure holding them for `openat2`.
        open_how: Whether the flags are in a structure, as in `openat2`.
        at_flags: The position of flags that may say not to follow a link.
        follow: Whether it follows a link at the end of a path when no flag
            says otherwise.
        root: Whether it may change the root or mounts its process sees.
        mounts: Whether it changes the mounts, whatever the process sees.
    """

    name: str
    paths: tuple[PathArg, ...] = ()
    fd: int | None = None
    open_flags: int | None = None
    open_how: bool = False
    at_flags: int | None = None
    follow: bool = True
    root: bool = False
    mounts: bool = False


@dataclass(frozen=True)
class Table:
    """The syscalls of one architecture.

    Attributes:
        machine: The machine's name, as `uname` gives it.
        audit_arch: The kernel's number for the architecture, which a
            syscall stop reports.
        calls: Each syscall, by its number.
    """

    machine: str
    audit_arch: int
    calls: Mapping[int, Syscall]


@dataclass(frozen=True)
class Request:
    """What one call asks of the recorder.

    Attributes:
        kind: What the call does to the path or folder.
        path: The address of the path in the process, or None for a folder
            named by its descriptor.
        dirfd: The descriptor the path is relative to, with -100 for the
            working folder, or None when the call has no such argument.
        follow: Whether a link at the end of the path is followed.
        fd: The descriptor of a folder the call lists.
    """

    kind: Kind
    path: int | None
    dirfd: int | None
    follow: bool = True
    fd: int | None = None


def _path(kind: Kind, *, follow: bool = True) -> Syscall:
    return Syscall("", (PathArg(0, None, kind),), follow=follow)


def _at(kind: Kind, *, flags: int | None = None, follow: bool = True) -> Syscall:
    return Syscall("", (PathArg(1, 0, kind),), at_flags=flags, follow=follow)


def _two(first: Kind, second: Kind, *, at: bool) -> Syscall:
    if at:
        paths = (PathArg(1, 0, first), PathArg(3, 2, second))
    else:
        paths = (PathArg(0, None, first), PathArg(1, None, second))
    return Syscall("", paths)


_READ, _EXEC, _STAT, _WRITE = Kind.READ, Kind.EXEC, Kind.STAT, Kind.WRITE


def _read_specs() -> dict[str, Syscall]:
    """Describe the calls that open, run or look at a path."""
    return {
        "open": Syscall("", (PathArg(0, None, _READ),), open_flags=1),
        "creat": _path(_WRITE),
        "openat": Syscall("", (PathArg(1, 0, _READ),), open_flags=2),
        "openat2": Syscall("", (PathArg(1, 0, _READ),), open_flags=2, open_how=True),
        "execve": _path(_EXEC),
        "execveat": _at(_EXEC),
        "getdents": Syscall("", fd=0),
        "getdents64": Syscall("", fd=0),
        "stat": _path(_STAT),
        "lstat": _path(_STAT, follow=False),
        "access": _path(_STAT),
        "readlink": _path(_STAT, follow=False),
        "statfs": _path(_STAT),
        "chdir": _path(_STAT),
        "getxattr": _path(_STAT),
        "lgetxattr": _path(_STAT, follow=False),
        "listxattr": _path(_STAT),
        "llistxattr": _path(_STAT, follow=False),
        "newfstatat": _at(_STAT, flags=3),
        "statx": _at(_STAT, flags=2),
        "faccessat": _at(_STAT),
        "faccessat2": _at(_STAT, flags=3),
        "readlinkat": _at(_STAT, follow=False),
        "inotify_add_watch": Syscall("", (PathArg(1, None, _STAT),)),
    }


def _write_specs() -> dict[str, Syscall]:
    """Describe the calls that change a path."""
    return {
        "truncate": _path(_WRITE),
        "mkdir": _path(_WRITE),
        "rmdir": _path(_WRITE),
        "unlink": _path(_WRITE),
        "chmod": _path(_WRITE),
        "chown": _path(_WRITE),
        "lchown": _path(_WRITE),
        "mknod": _path(_WRITE),
        "utime": _path(_WRITE),
        "utimes": _path(_WRITE),
        "setxattr": _path(_WRITE),
        "lsetxattr": _path(_WRITE),
        "removexattr": _path(_WRITE),
        "lremovexattr": _path(_WRITE),
        "rename": _two(_WRITE, _WRITE, at=False),
        "link": _two(_STAT, _WRITE, at=False),
        "symlink": Syscall("", (PathArg(1, None, _WRITE),)),
        "mkdirat": _at(_WRITE),
        "mknodat": _at(_WRITE),
        "unlinkat": _at(_WRITE),
        "fchmodat": _at(_WRITE),
        "fchownat": _at(_WRITE),
        "utimensat": _at(_WRITE),
        "futimesat": _at(_WRITE),
        "symlinkat": Syscall("", (PathArg(2, 1, _WRITE),)),
        "renameat": _two(_WRITE, _WRITE, at=True),
        "renameat2": _two(_WRITE, _WRITE, at=True),
        "linkat": _two(_STAT, _WRITE, at=True),
    }


def _root_specs() -> dict[str, Syscall]:
    """Describe the calls that change the root or the mounts."""
    return {
        "chroot": Syscall("", (PathArg(0, None, _STAT),), root=True),
        "pivot_root": Syscall("", (PathArg(0, None, _STAT),), root=True),
        "unshare": Syscall("", root=True),
        "setns": Syscall("", root=True),
        "mount": Syscall("", (PathArg(1, None, _STAT),), root=True, mounts=True),
        "umount2": Syscall("", (PathArg(0, None, _STAT),), root=True, mounts=True),
        "move_mount": Syscall("", root=True, mounts=True),
    }


def _specs() -> dict[str, Syscall]:
    """Describe each call by name, with a blank name that `_table` fills."""
    return {**_read_specs(), **_write_specs(), **_root_specs()}


def _table(machine: str, audit_arch: int, numbers: Mapping[str, int]) -> Table:
    specs = _specs()
    calls = {
        number: replace(specs[name], name=name) for name, number in numbers.items()
    }
    return Table(machine, audit_arch, calls)


def _tables() -> dict[str, Table]:
    """Make each machine's table, which `table_for` does when asked for one."""
    aarch64 = _table("aarch64", syscalls_aarch64.AUDIT_ARCH, syscalls_aarch64.NUMBERS)
    x86_64 = _table("x86_64", syscalls_x86_64.AUDIT_ARCH, syscalls_x86_64.NUMBERS)
    return {"aarch64": aarch64, "arm64": aarch64, "x86_64": x86_64}


def table_for(machine: str) -> Table:
    """Find the table of a machine.

    Args:
        machine: The machine's name, as `uname` gives it.

    Returns:
        Its table.

    Raises:
        NoTableError: If the recorder has none for the machine.
    """
    tables = _tables()
    if machine not in tables:
        raise NoTableError(machine)
    return tables[machine]


def _signed32(value: int) -> int:
    value &= 0xFFFFFFFF
    return value - (1 << 32) if value & 0x80000000 else value


def _kind_of_open(flags: int) -> Kind:
    return _WRITE if flags & _WRITING_OPEN_FLAGS else _READ


def requests(
    call: Syscall, args: Sequence[int], read_how: Callable[[int], int]
) -> list[Request]:
    """Say what a call asks of the recorder, given its arguments.

    Args:
        call: The syscall.
        args: The six argument registers of the call.
        read_how: Reads the flags of an `open_how` structure at an address,
            for the calls whose flags are in one.

    Returns:
        One request for each path or folder the call names.
    """
    follow = call.follow
    if call.at_flags is not None:
        flags = _signed32(args[call.at_flags])
        follow = follow and not flags & _AT_SYMLINK_NOFOLLOW
    open_kind: Kind | None = None
    if call.open_flags is not None:
        flags = (
            read_how(args[call.open_flags]) if call.open_how else args[call.open_flags]
        )
        open_kind = _kind_of_open(flags & 0xFFFFFFFFFFFFFFFF)
    found = [
        Request(
            open_kind if open_kind and path.kind is _READ else path.kind,
            args[path.path],
            None if path.dirfd is None else _signed32(args[path.dirfd]),
            follow,
        )
        for path in call.paths
    ]
    if call.fd is not None:
        found.append(Request(Kind.LIST, None, None, fd=_signed32(args[call.fd])))
    return found
