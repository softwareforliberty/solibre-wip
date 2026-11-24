#!/bin/sh
#
# Run clang-tidy on one C++ source, unless it was clean the last time with the
# same key (gate-speed R2). The key is a hash of everything clang-tidy's result
# depends on: the source after preprocessing, with its line markers and its
# comments (-CC), so every header it includes counts, and so does a NOLINT or
# a documentation comment; the compiler arguments, and the contents of any
# --config=<file> among them, whose warning flags preprocessing doesn't show;
# clang-tidy's version; and the configuration clang-tidy uses for the source.
# Only a clean run, one that exits 0 and prints no finding, is remembered, so a
# source with a finding is analysed every time. clang-tidy prints its findings
# on stdout; its count of the warnings it hid, on stderr, is passed through
# and doesn't count.
#
# Usage: tidy-cached.sh <source> [<compiler argument>]...
#
# TIDY_CACHE names the folder of remembered keys. When it is empty or unset,
# every source is analysed, as in a full run, and nothing is remembered.
# TIDY_READ=0 analyses every source but still remembers the clean ones. The
# tools are named by CLANG_TIDY (default clang-tidy-18) and CLANG_CXX (default
# clang++-18).
#
# Guides: languages/SH
# Test: tests/scripts/tidy_cached.bats

set -eu

readonly CLANG_TIDY="${CLANG_TIDY:-clang-tidy-18}"
readonly CLANG_CXX="${CLANG_CXX:-clang++-18}"
readonly USAGE='usage: tidy-cached.sh <source> [<compiler argument>]...'

# Prints the key of the source and arguments given: the hash of their inputs.
key_of() {
  source_file="$1"
  shift
  {
    "${CLANG_CXX}" -E -CC "$@" "${source_file}" 2>&1 || true
    "${CLANG_TIDY}" --version 2>&1 || true
    "${CLANG_TIDY}" --dump-config "${source_file}" 2>&1 || true
    printf '%s\n' "$@"
    for argument; do
      case "${argument}" in
        --config=*) cat -- "${argument#--config=}" 2>&1 || true ;;
        *) ;;
      esac
    done
  } | sha256sum | cut -d ' ' -f 1
}

main() {
  if [ "$#" -lt 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  source_file="$1"
  shift
  key=''
  if [ -n "${TIDY_CACHE:-}" ]; then
    key="$(key_of "${source_file}" "$@")"
    if [ "${TIDY_READ:-1}" != 0 ] && [ -e "${TIDY_CACHE}/${key}" ]; then
      return 0
    fi
  fi
  status=0
  output="$("${CLANG_TIDY}" --quiet "${source_file}" -- "$@")" || status=$?
  if [ -n "${output}" ]; then
    printf '%s\n' "${output}"
  fi
  if [ "${status}" -eq 0 ] && [ -z "${output}" ] && [ -n "${key}" ]; then
    mkdir -p -- "${TIDY_CACHE}"
    : >"${TIDY_CACHE}/${key}"
  fi
  return "${status}"
}

main "$@"
