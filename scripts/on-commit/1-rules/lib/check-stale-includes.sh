#!/usr/bin/env bash
#
# Task: checks that no include names a header moved or deleted since HEAD
#
# Check that no C or C++ file of ours includes a header by a path that a
# header moved or deleted since HEAD had, staged or not. A move made by a
# command skips the write-time check, and a test still including the old
# path was found only minutes into the gate's lint, as "file not found"
# (files-app, 2026-12-27); this check takes a second. An include's path
# names a header when the header's path is it or ends with "/" and it, after
# its leading "./" and "../" parts; it is stale only when no file there now
# has such a path, so a header of the same name elsewhere keeps it.
#
# Usage: check-stale-includes.sh
#
# Each stale include is printed as <file>:<line>: <problem>. Exit status: 0
# when there is none, 1 when there is one.
#
# Guides: languages/BASH

set -euo pipefail

# Prints the headers HEAD holds that the working tree no longer does.
gone_headers() {
  local path
  # ls-tree takes no globs: every path, then the headers.
  while IFS= read -r path; do
    [[ "${path}" != *.h || -e "${path}" ]] || printf '%s\n' "${path}"
  done < <(git ls-tree -r --name-only HEAD)
}

# Prints the paths of the files there now, tracked or not, but not ignored.
present_files() {
  local path
  while IFS= read -r path; do
    [[ ! -e "${path}" ]] || printf '%s\n' "${path}"
  done < <(git ls-files --cached --others --exclude-standard)
}

# Prints each quoted include of our C and C++ files as <file>:<line>:<line's
# text>.
includes() {
  git grep --untracked -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*"[^"]+"' \
    -- '*.c' '*.cc' '*.h' ':!vendor/*' || true
}

main() {
  cd -- "$(git rev-parse --show-toplevel)"
  local gone
  gone="$(gone_headers)"
  [[ -n "${gone}" ]] || return 0
  # Every path and each of its endings after a "/", for the gone headers and
  # for the files there now; then each include whose path ends a gone header
  # and no file there now. The three come as files, in that order: macOS awk
  # takes no line break in a -v value.
  awk '
    function endings(path, into,    rest) {
      into[path] = 1
      rest = path
      while (sub(/^[^\/]*\//, "", rest)) {
        into[rest] = 1
      }
    }
    FNR == 1 {
      part++
    }
    part == 1 {
      endings($0, gone_ending)
      next
    }
    part == 2 {
      endings($0, present_ending)
      next
    }
    {
      line = $0
      file = line
      sub(/:.*/, "", file)
      rest = substr(line, length(file) + 2)
      number = rest
      sub(/:.*/, "", number)
      text = substr(rest, length(number) + 2)
      match(text, /"[^"]+"/)
      named = substr(text, RSTART + 1, RLENGTH - 2)
      while (sub(/^\.\.?\//, "", named)) {
      }
      if ((named in gone_ending) && !(named in present_ending)) {
        printf "%s:%s: includes \"%s\", a header moved or deleted since HEAD: include it by its new path\n", file, number, named
        found = 1
      }
    }
    END {
      exit found ? 1 : 0
    }' <(printf '%s\n' "${gone}") <(present_files) <(includes)
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../../lib/script-log.sh"
script_log_start "$@"
main "$@"
