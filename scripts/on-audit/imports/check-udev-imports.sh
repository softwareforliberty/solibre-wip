#!/usr/bin/env bash
#
# Task: fails when our libudev imports more than it may
#
# Fail when our libudev imports more than it may (R17): the libc functions its
# edges need, libc++'s symbols and `operator new` and `operator delete`, and
# `fnmatch`. It imports no stdio, `write`, `exit` or `abort`, so it prints and
# exits nothing, except through libc++'s `std::__libcpp_verbose_abort`, which
# prints as libc++ ends the process (R4). Only the imports are checked: the
# exports are the version script's, and libinput's imports are checked with
# the edition image.
#
# Usage: check-udev-imports.sh <nm> <libudev.so.1>
#
# Guides: languages/BASH

set -euo pipefail

# The libc functions the edges call.
# shellcheck disable=SC2034 # The sourced check reads the three lists.
readonly LIBC_NAMES=(__cxa_finalize __errno_location __stack_chk_fail bcmp bind
  close closedir fcntl fdopendir fnmatch fstat fstatat memchr memcmp memcpy
  memmove memset openat read readdir readlinkat recvmsg socket strcmp strlen)
# libc++ (`std::__1`) and the allocation operators: new, new[], delete,
# delete[], and the sized deletes.
# shellcheck disable=SC2034
readonly CXX_ALLOWED='^_ZNSt3__1|^_Zn[wa]m$|^_Zd[la]Pv(m)?$'
# What the C++ names of libc++ must not reach: the streams, which write.
# shellcheck disable=SC2034
readonly CXX_FORBIDDEN='ostream|istream|ios_base|streambuf|filebuf|[0-9](cout|cerr|clog|cin)E'

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly HERE
# shellcheck source=scripts/lib/import-check.sh disable=SC1091
source "${HERE}/../../lib/import-check.sh"

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../lib/script-log.sh"
script_log_start "$@"
check_imports '<libudev.so.1>' "$@"
