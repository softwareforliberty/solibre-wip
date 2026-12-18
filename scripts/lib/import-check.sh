#!/usr/bin/env bash
#
# The import check the helpers' and our libudev's scripts share: the
# undefined symbols of a built file, each of which must be a libc name the
# script lists or a libc++ name it allows. A script sets LIBC_NAMES (an
# array), CXX_ALLOWED and CXX_FORBIDDEN, sources this file, and calls
# check_imports.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced.
# Used by: scripts/on-audit/imports/check-helper-imports.sh and scripts/on-audit/imports/check-udev-imports.sh,
#          during the commit gate's compile checks.
#
# Guides: languages/BASH

# Prints the regex of the libc names allowed: the functions listed, and the
# runtime's weak hooks.
libc_allowed() {
  local IFS='|'
  printf '^(%s)$|^_ITM_(de)?registerTMCloneTable$' "${LIBC_NAMES[*]}"
}

# Prints the name of each symbol the file leaves undefined, one per line.
imports() {
  "$1" -D --undefined-only "$2" | awk 'NF >= 2 { print $NF }'
}

# Takes the file's description for the usage line, then the arguments of the
# script, <nm> and the file. Prints each import that is not allowed, and gives
# 1 when there is one, 2 for a wrong usage.
check_imports() {
  local usage="$1"
  shift
  if (($# != 2)); then
    printf 'usage: %s <nm> %s\n' "${0##*/}" "${usage}" >&2
    return 2
  fi
  local nm_tool="$1" file="$2" names status=0 name allowed
  allowed="$(libc_allowed)"
  names="$(imports "${nm_tool}" "${file}")"
  while IFS= read -r name; do
    [[ -n "${name}" ]] || continue
    if [[ "${name}" =~ ${allowed} ]] \
      || { [[ "${name}" =~ ${CXX_ALLOWED} ]] && [[ ! "${name}" =~ ${CXX_FORBIDDEN} ]]; }; then
      continue
    fi
    printf '%s: imports %s\n' "${file}" "${name}" >&2
    status=1
  done <<<"${names}"
  return "${status}"
}
