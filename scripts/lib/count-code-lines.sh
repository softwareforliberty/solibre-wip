#!/usr/bin/env bash
#
# Task: prints how many lines of code the given C++ files hold
#
# Prints how many lines of code the given C++ files hold (display-core Q4):
# every line but the blank ones and the comment lines (`//`). Preprocessor
# lines and lines of closing braces count. A line with code and a trailing
# comment counts once.
#
# When:    in the commit gate's line count check (display-core Q4).
# How:     run (sh).
# Started: scripts/on-commit/1-rules/bundle-rules.bash (helper sizes).
#
# Usage: count-code-lines.sh [<file>...]
#
# Exit status: 0, or 2 when a file can't be read.
#
# Guides: languages/BASH

set -euo pipefail

# The lines that are not code, as one extended regex.
readonly NOT_CODE='^[[:space:]]*($|//)'

main() {
  local file total=0 count
  for file; do
    [[ -r "${file}" ]] || {
      printf '%s: cannot read %s\n' "${0##*/}" "${file}" >&2
      return 2
    }
    count="$(grep -Evc -e "${NOT_CODE}" -- "${file}" || true)"
    total=$((total + count))
  done
  printf '%d\n' "${total}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
