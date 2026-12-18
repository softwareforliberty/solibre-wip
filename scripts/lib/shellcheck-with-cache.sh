#!/bin/sh
#
# Task: runs ShellCheck on one shell file unless it was clean with these inputs
#
# Run ShellCheck with external sources (-x) on one shell file, unless it was
# clean the last time with the same inputs. The key is a hash of everything
# the result depends on: the file's path and contents; the path and contents,
# or absence, of each file it sources, directly or through others, which the
# caller names, as -x reads them; ShellCheck's version; and the project's
# .shellcheckrc, read from the top of the checkout, where this runs. A file
# ShellCheck can't follow, such as one sourced by a path built at run time,
# isn't read under -x either, so it isn't part of the result. Only a clean
# run, one that exits 0 and prints nothing, is remembered, so a file with a
# finding is checked every time.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     run (sh) in the dev container, once per shell file.
# Used by: the shell lint, scripts/on-commit/3-lint/shell-shellcheck.bash.
#
# Usage: shellcheck-with-cache.sh <file> [<sourced file>...]
#
# SHELLCHECK_CACHE names the folder of remembered keys. When it is empty or
# unset, every file is checked and nothing is remembered.
#
# Guides: languages/SH

set -eu

readonly USAGE='usage: shellcheck-with-cache.sh <file> [<sourced file>...]'

# Prints a path and its contents, or that it is missing, as the key holds it.
describe() {
  printf 'path %s\n' "$1"
  if [ -f "$1" ]; then
    cat -- "$1"
  else
    printf 'missing\n'
  fi
}

# Sets key to the hash of the files given and the settings.
make_key() {
  key="$({
    for _make_key_path; do
      describe "${_make_key_path}"
    done
    shellcheck --version
    describe .shellcheckrc
    printf 'flags -x\n'
  } | sha256sum | cut -d ' ' -f 1)"
}

# Remembers the key as a clean result, written whole by rename.
remember() {
  mkdir -p -- "${SHELLCHECK_CACHE}"
  : >"${SHELLCHECK_CACHE}/${key}.new.$$"
  mv -- "${SHELLCHECK_CACHE}/${key}.new.$$" "${SHELLCHECK_CACHE}/${key}"
}

main() {
  if [ "$#" -lt 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    exit 2
  fi
  key=''
  if [ -n "${SHELLCHECK_CACHE:-}" ]; then
    make_key "$@"
    if [ -e "${SHELLCHECK_CACHE}/${key}" ]; then
      script_skip "$1 was clean before with the same inputs (key ${key})"
    fi
  fi
  status=0
  output="$(shellcheck -x "$1" 2>&1)" || status=$?
  if [ -n "${output}" ]; then
    printf '%s\n' "${output}"
  fi
  if [ "${status}" -eq 0 ] && [ -z "${output}" ] && [ -n "${key}" ]; then
    remember
  fi
  [ "${status}" -eq 0 ] \
    || script_fail "ShellCheck found problems in $1" "${status}"
  [ -z "${output}" ] || script_log_note "ShellCheck printed notes on $1"
  return 0
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
