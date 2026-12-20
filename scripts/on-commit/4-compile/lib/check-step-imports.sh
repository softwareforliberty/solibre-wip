#!/usr/bin/env bash
#
# Task: fails when a steps object calls outside sys/ and its allowlist
#
# Fail when a steps object calls a function that no steps, sys/ or core
# object defines and the libc allowlist doesn't match. This keeps the steps
# reaching Linux only through sys/.
#
# Usage: check-step-imports.sh <nm> <allowed-regex> <steps.o>... -- <lib.o>...
# Gate check: step imports
# Gate check: sandbox imports

set -euo pipefail

# Prints the name of each symbol the objects leave undefined, one per line.
undefined_symbols() {
  local nm_tool="$1" object="$2"
  "${nm_tool}" --undefined-only --format=posix "${object}" \
    | awk 'NF >= 2 { print $1 }'
}

# Prints the name of each symbol the objects define, one per line.
defined_symbols() {
  local nm_tool="$1"
  shift
  "${nm_tool}" --defined-only --format=posix "$@" \
    | awk 'NF >= 2 { print $1 }'
}

main() {
  if (($# < 3)); then
    printf 'usage: %s <nm> <allowed-regex> <steps.o>... -- <lib.o>...\n' \
      "${0##*/}" >&2
    script_log_reason 'the arguments do not match the usage'
    return 2
  fi

  local nm_tool="$1" allowed="$2"
  shift 2

  local steps=() libs=()
  while (($# > 0)) && [[ "$1" != -- ]]; do
    steps+=("$1")
    shift
  done
  if (($# == 0)); then
    printf '%s: missing -- before the library objects\n' "${0##*/}" >&2
    return 2
  fi
  shift
  libs=("$@")

  local defined object symbol status=0
  defined="$(defined_symbols "${nm_tool}" "${steps[@]}" "${libs[@]}")"
  for object in "${steps[@]}"; do
    while read -r symbol; do
      if grep -Fxq -- "${symbol}" <<<"${defined}" \
        || grep -Eq -- "${allowed}" <<<"${symbol}"; then
        continue
      fi
      printf '%s: calls %s\n' "${object}" "${symbol}" >&2
      status=1
    done < <(undefined_symbols "${nm_tool}" "${object}")
  done
  return "${status}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../../lib/script-log.sh"
script_log_start "$@"
main "$@"
