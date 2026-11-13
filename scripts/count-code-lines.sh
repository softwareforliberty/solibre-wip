#!/usr/bin/env bash
#
# Prints how many lines of code the given C++ files hold (display-core Q4):
# every line but the blank ones, the comment lines (`//`), the preprocessor
# lines (includes, header guards) and the lines of closing braces, brackets and
# semicolons alone. A line with code and a trailing comment counts once.
#
# Usage: count-code-lines.sh [<file>...]
#
# Exit status: 0, or 2 when a file can't be read.
#
# Guides: languages/BASH
# Test: tests/scripts/count_code_lines.bats

set -euo pipefail

# The lines that are not code, as one extended regex.
readonly NOT_CODE='^[[:space:]]*($|//|#|[]})\;,]+[[:space:]]*(//.*)?$)'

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

main "$@"
