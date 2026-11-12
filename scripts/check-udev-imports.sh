#!/usr/bin/env bash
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
# Test: tests/scripts/check_udev_imports.bats

set -euo pipefail

# The libc functions the edges call.
readonly LIBC_NAMES=(__cxa_finalize __errno_location __stack_chk_fail bcmp bind
  close closedir fcntl fdopendir fnmatch fstat fstatat memchr memcmp memcpy
  memmove memset openat read readdir readlinkat recvmsg socket strcmp strlen)
# libc++ (`std::__1`) and the allocation operators: new, new[], delete,
# delete[], and the sized deletes.
readonly CXX_ALLOWED='^_ZNSt3__1|^_Zn[wa]m$|^_Zd[la]Pv(m)?$'
# What the C++ names of libc++ must not reach: the streams, which write.
readonly CXX_FORBIDDEN='ostream|istream|ios_base|streambuf|filebuf|[0-9](cout|cerr|clog|cin)E'

# Prints the regex of the libc names allowed: the functions above, and the
# runtime's weak hooks.
libc_allowed() {
  local IFS='|'
  printf '^(%s)$|^_ITM_(de)?registerTMCloneTable$' "${LIBC_NAMES[*]}"
}

# Prints the name of each symbol the library leaves undefined, one per line.
imports() {
  "$1" -D --undefined-only "$2" | awk 'NF >= 2 { print $NF }'
}

main() {
  if (($# != 2)); then
    printf 'usage: %s <nm> <libudev.so.1>\n' "${0##*/}" >&2
    return 2
  fi
  local nm_tool="$1" library="$2" names status=0 name allowed
  allowed="$(libc_allowed)"
  names="$(imports "${nm_tool}" "${library}")"
  while IFS= read -r name; do
    [[ -n "${name}" ]] || continue
    if [[ "${name}" =~ ${allowed} ]] \
      || { [[ "${name}" =~ ${CXX_ALLOWED} ]] && [[ ! "${name}" =~ ${CXX_FORBIDDEN} ]]; }; then
      continue
    fi
    printf '%s: imports %s\n' "${library}" "${name}" >&2
    status=1
  done <<<"${names}"
  return "${status}"
}

main "$@"
