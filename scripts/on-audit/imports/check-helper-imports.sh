#!/usr/bin/env bash
#
# Task: fails when a display helper imports more than its job needs
#
# Fail when a display helper imports more than its job needs (seat-helper-split
# R5, R14): the libc functions its edges call and libc++'s symbols with the
# allocation operators. Both helpers share the list of what the serve loop and
# the transport call.
#
# The process helper adds the calls that start and sweep processes and give a
# child its identity (`fork`, `_exit`, `waitid`, `setsid`, `setgroups`,
# `setresuid`, `setresgid`, `chdir`, `dup2`, `pipe2`, `kill`, `geteuid`,
# `getdents`, `sigtimedwait`, `socketpair` and `send`, which make and write
# the start gate (desktop Q6), and `wmemchr`, which libc++'s `std::find` over
# the 32-bit pids calls). It has no `ioctl` and makes and changes no
# folder: no `mkdirat`, `fchmod`, `fchmodat`, `fchown`, `fchownat` or
# `readlinkat`.
#
# The device helper has those calls and none that starts, runs, signals or
# traces a process or changes its ids, and it adds the sandbox archive's
# `__stack_chk_fail`. The archive's other imports (`prctl`, `syscall` and
# errno's location) are in the shared list.
#
# `execveat`, `pidfd_open`, `pidfd_send_signal`, `capset` and the Landlock
# calls have no musl wrapper and go through `syscall`, which the import check
# cannot see into; the tests of each pin them. Neither helper has stdio, the
# environment, malloc, sealed memory or a stream. Only the imports are
# checked.
#
# Usage: check-helper-imports.sh <device|process> <nm> <program>
#
# Exit status: 0 when every import is allowed, 1 when one is not, 2 on a wrong
# usage.
#
# Guides: languages/BASH

set -euo pipefail

readonly USAGE='usage: check-helper-imports.sh <device|process> <nm> <program>'

# What both helpers' edges call.
readonly COMMON_NAMES=(__cxa_finalize __errno_location __libc_start_main
  accept4 bcmp bind close fcntl fstat fstatat getpeername getsockopt listen
  memchr memcmp memcpy memmove memset open openat poll prctl pthread_sigmask
  read recvmsg sendmsg shutdown sigaddset sigemptyset signalfd socket
  strerror strlen syscall umask unlink unlinkat write)
readonly PROCESS_NAMES=(_exit chdir dup2 fork geteuid getdents kill pipe2
  send setgroups setresgid setresuid setsid sigtimedwait socketpair waitid
  wmemchr)
readonly DEVICE_NAMES=(__stack_chk_fail fchmod fchmodat fchown fchownat ioctl
  mkdirat readlinkat)

# libc++ (`std::__1`), the allocation operators (new, new[], delete, delete[],
# the sized deletes, the non-throwing new) and `std::nothrow`.
# shellcheck disable=SC2034 # The sourced check reads the two patterns.
readonly CXX_ALLOWED='^_ZNK?St3__1|^_Zn[wa]m(RKSt9nothrow_t)?$|^_Zd[la]Pv(m)?$|^_ZSt7nothrow$'
# What the C++ names of libc++ must not reach: the streams, which write, the
# file and string streams among them. libc++'s std::filesystem is allowed: the
# process helper reads the process names through its std::error_code
# overloads.
# shellcheck disable=SC2034
readonly CXX_FORBIDDEN='ostream|istream|ios_base|streambuf|filebuf|fstream|stringstream|[0-9](cout|cerr|clog|cin)E'

if (($# != 3)); then
  printf '%s\n' "${USAGE}" >&2
  script_log_reason 'the arguments do not match the usage'
  exit 2
fi
case "$1" in
  device) LIBC_NAMES=("${COMMON_NAMES[@]}" "${DEVICE_NAMES[@]}") ;;
  process) LIBC_NAMES=("${COMMON_NAMES[@]}" "${PROCESS_NAMES[@]}") ;;
  *)
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    exit 2
    ;;
esac
shift
# shellcheck disable=SC2034 # The sourced check reads it.
readonly LIBC_NAMES

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly HERE
# shellcheck source=scripts/lib/import-check.sh disable=SC1091
source "${HERE}/../../lib/import-check.sh"

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../lib/script-log.sh"
script_log_start "$@"
check_imports '<program>' "$@"
