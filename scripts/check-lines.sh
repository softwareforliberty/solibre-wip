#!/usr/bin/env bash
#
# Check the lines of the given files against one rule, printing each match as
# <file>:<line number>:<line>. The patterns live here and nowhere else.
#
# Usage: check-lines.sh r9|r12|class-block [<file>...]
#
# Exit status: 0 when no line matches, 1 when a line does.
#
# Guides: languages/BASH
# Test: tests/scripts/check_lines.bats

set -euo pipefail

# Prints the extended regex of a rule, or fails for an unknown rule.
rule_regex() {
  case "$1" in
    class-block) printf 'class/block' ;;
    *) return 1 ;;
  esac
}

main() {
  local regex
  if (($# < 1)) || ! regex="$(rule_regex "$1")"; then
    printf 'usage: %s r9|r12|class-block [<file>...]\n' "${0##*/}" >&2
    return 2
  fi
  shift

  local file matched=0 status
  for file in "$@"; do
    status=0
    LC_ALL=C grep -nHE -e "${regex}" -- "${file}" || status=$?
    if ((status == 0)); then
      matched=1
    fi
  done
  return "${matched}"
}

main "$@"
