#!/bin/sh
#
# Task: checks each C++ file of a folder fails to compile as it expects
#
# Check that each C++ file of a folder fails to compile, with a diagnostic that
# names what the file's `// expect:` line says.
#
# Usage: check-compile-fail.sh <folder> <compiler> [<flag>...]
# Gate check: config compile-fail cases

set -eu

main() {
  folder="$1"
  shift
  status=0
  for file in "${folder}"/*.cc; do
    [ -e "${file}" ] || continue
    want="$(sed -n 's|^// expect: ||p' "${file}")"
    if [ -z "${want}" ]; then
      echo "check-compile-fail: ${file} has no expect line" >&2
      status=1
    elif output="$("$@" -fsyntax-only "${file}" 2>&1)"; then
      echo "check-compile-fail: ${file} compiled" >&2
      status=1
    elif ! printf '%s\n' "${output}" | grep -qF -- "${want}"; then
      echo "check-compile-fail: ${file} fails without naming ${want}" >&2
      status=1
    fi
  done
  exit "${status}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../../lib/script-log.sh"
script_log_start "$@"
main "$@"
