"""The x86_64 numbers of the syscalls the recorder reads.

The architecture has the old forms of the calls that name a path, such as
`open`, beside their `*at` forms.
"""

from __future__ import annotations

from typing import Final

# The kernel's AUDIT_ARCH_X86_64, which a syscall stop reports.
AUDIT_ARCH: Final = 0xC000003E

NUMBERS: Final = {
    "open": 2,
    "stat": 4,
    "lstat": 6,
    "access": 21,
    "execve": 59,
    "truncate": 76,
    "getdents": 78,
    "chdir": 80,
    "rename": 82,
    "mkdir": 83,
    "rmdir": 84,
    "creat": 85,
    "link": 86,
    "unlink": 87,
    "symlink": 88,
    "readlink": 89,
    "chmod": 90,
    "chown": 92,
    "lchown": 94,
    "mknod": 133,
    "utime": 132,
    "pivot_root": 155,
    "chroot": 161,
    "mount": 165,
    "umount2": 166,
    "statfs": 137,
    "setxattr": 188,
    "lsetxattr": 189,
    "getxattr": 191,
    "lgetxattr": 192,
    "listxattr": 194,
    "llistxattr": 195,
    "removexattr": 197,
    "lremovexattr": 198,
    "getdents64": 217,
    "utimes": 235,
    "inotify_add_watch": 254,
    "openat": 257,
    "mkdirat": 258,
    "mknodat": 259,
    "fchownat": 260,
    "futimesat": 261,
    "newfstatat": 262,
    "unlinkat": 263,
    "renameat": 264,
    "linkat": 265,
    "symlinkat": 266,
    "readlinkat": 267,
    "fchmodat": 268,
    "faccessat": 269,
    "utimensat": 280,
    "unshare": 272,
    "setns": 308,
    "renameat2": 316,
    "execveat": 322,
    "statx": 332,
    "move_mount": 429,
    "openat2": 437,
    "faccessat2": 439,
}
