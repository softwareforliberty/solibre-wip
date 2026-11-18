#!/usr/bin/env bash
#
# Fail when the seat helper imports more than its job needs (R8, R15): the libc
# functions its edges call and libc++'s symbols with the allocation operators.
# The process side adds `fork`, `_exit`, `waitid` and the child's calls
# (R9, R10), `getdents` and `read` for the sweep (R13), `pipe2`, and `kill`
# for the sweep's child, which calls `kill(-1, SIGKILL)` after it has become
# the identity (R13); no memfd
# or `mmap` enters, as the helper links no sealed memory. `execveat`,
# `pidfd_open`, `pidfd_send_signal` and `capset` have no musl wrapper, so they
# go through `syscall`, which the import check cannot see into; the tests of
# process_ops.cc and privileges.cc pin them. No other way to start, signal or
# trace a process is among the imports (vfork, clone, exec, spawn, ptrace and
# the like), nor stdio, the environment or malloc. Only the
# imports are checked.
#
# Usage: check-seat-imports.sh <nm> <seat-helper>
#
# Guides: languages/BASH
# Test: tests/scripts/check_seat_imports.bats

set -euo pipefail

# The libc functions the edges call.
# shellcheck disable=SC2034 # The sourced check reads the three lists.
readonly LIBC_NAMES=(__cxa_finalize __errno_location __libc_start_main _exit
  accept4 bcmp bind chdir close dup2 fchmod fchmodat fchown fchownat fcntl
  fork fstat fstatat getdents geteuid getpeername getsockopt ioctl kill listen
  memchr memcmp memcpy memmove memset mkdirat open openat pipe2 poll prctl
  pthread_sigmask read readlinkat recvmsg sendmsg setgroups setresgid
  setresuid setsid shutdown sigaddset sigemptyset signalfd sigtimedwait socket
  strerror strlen syscall umask unlink unlinkat waitid write)
# libc++ (`std::__1`), the allocation operators (new, new[], delete, delete[],
# the sized deletes, the non-throwing new) and `std::nothrow`.
# shellcheck disable=SC2034
readonly CXX_ALLOWED='^_ZNSt3__1|^_Zn[wa]m(RKSt9nothrow_t)?$|^_Zd[la]Pv(m)?$|^_ZSt7nothrow$'
# What the C++ names of libc++ must not reach: the streams, which write.
# shellcheck disable=SC2034
readonly CXX_FORBIDDEN='ostream|istream|ios_base|streambuf|filebuf|[0-9](cout|cerr|clog|cin)E'

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly HERE
# shellcheck source=imports-lib.sh disable=SC1091
source "${HERE}/imports-lib.sh"

check_imports '<seat-helper>' "$@"
