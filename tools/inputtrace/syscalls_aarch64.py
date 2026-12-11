"""The aarch64 numbers of the syscalls the recorder reads.

The architecture has only the `*at` forms of the calls that name a path, so
this list has no `open`, `stat`, `access` or `readlink`.
"""

from __future__ import annotations

from typing import Final

# The kernel's AUDIT_ARCH_AARCH64, which a syscall stop reports.
AUDIT_ARCH: Final = 0xC00000B7

NUMBERS: Final = {
    "setxattr": 5,
    "lsetxattr": 6,
    "getxattr": 8,
    "lgetxattr": 9,
    "listxattr": 11,
    "llistxattr": 12,
    "removexattr": 14,
    "lremovexattr": 15,
    "inotify_add_watch": 27,
    "mknodat": 33,
    "mkdirat": 34,
    "unlinkat": 35,
    "symlinkat": 36,
    "linkat": 37,
    "umount2": 39,
    "mount": 40,
    "pivot_root": 41,
    "statfs": 43,
    "truncate": 45,
    "faccessat": 48,
    "chdir": 49,
    "chroot": 51,
    "fchmodat": 53,
    "fchownat": 54,
    "openat": 56,
    "getdents64": 61,
    "readlinkat": 78,
    "newfstatat": 79,
    "utimensat": 88,
    "unshare": 97,
    "execve": 221,
    "setns": 268,
    "renameat": 38,
    "renameat2": 276,
    "execveat": 281,
    "statx": 291,
    "move_mount": 429,
    "openat2": 437,
    "faccessat2": 439,
}
