#!/usr/bin/env bash
#
# Fail when the seat helper imports more than its job needs (R8): the libc
# functions its edges call and libc++'s symbols with the allocation operators.
# Nothing that starts, signals or traces a process is among them (fork, clone,
# exec, spawn, kill, ptrace and the like), nor stdio, the environment or
# malloc. `prctl` and `syscall` are for DropPrivileges: musl has no capset, so
# it is the system call itself, and the import check cannot see which; the
# test of privileges.cc pins it. Only the imports are checked.
#
# Usage: check-seat-imports.sh <nm> <seat-helper>
#
# Guides: languages/BASH
# Test: tests/scripts/check_seat_imports.bats

set -euo pipefail

# The libc functions the edges call.
# shellcheck disable=SC2034 # The sourced check reads the three lists.
readonly LIBC_NAMES=(__cxa_finalize __errno_location __libc_start_main accept4
  bcmp bind close fchmod fchmodat fchown fchownat fstat fstatat getsockopt
  ioctl listen memchr memcmp memcpy memmove memset mkdirat open openat poll
  prctl pthread_sigmask readlinkat recvmsg sendmsg shutdown sigaddset
  sigemptyset signalfd socket strerror strlen syscall unlink unlinkat write)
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
