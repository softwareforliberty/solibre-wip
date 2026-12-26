#!/usr/bin/env bash
#
# Task: runs a written file's clang-tidy and keeps its findings in a record
#
# Run clang-tidy, as c++ lint does, on the sources a record names, and keep
# the findings in the files written: the lint that
# scripts/on-file-write/check-one-file.bash starts for each C++ write. It
# runs apart from the write's check, so a lint past TIDY_ON_WRITE_SECONDS
# goes on after that check returns, and the gate's `late c++ lint` check
# (scripts/on-commit/3-lint/cxx-clang-tidy-late.bash) reports what it found.
#
# Usage: scripts/on-file-write/lint-in-background.bash <record>
#
# The record is a folder under build/late-lint/ holding `sources`, the
# sources to lint, one a line, and `files`, each written file's SHA-256 and
# path as shasum prints them. It writes `findings`, then `status`, the lint's
# exit status, last, so a reader that sees `status` sees every finding.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=scripts/on-file-write/check-one-file.bash
source "$(dirname -- "${BASH_SOURCE[0]}")/check-one-file.bash"

main() {
  local record="$1" status=0
  local -a sources files
  cd -- "$(git rev-parse --show-toplevel)"
  mapfile -t sources <"${record}/sources"
  mapfile -t files < <(cut -d ' ' -f 3- -- "${record}/files")
  instance::open command || return
  # shellcheck disable=SC2034 # The gate's dev, sourced above, reads it.
  RUN_OPENED=1
  cxx_lint_files "${sources[@]}" >"${record}/output" 2>&1 || status=$?
  if ((status != 0)); then
    findings_in "${files[@]}" <"${record}/output" >"${record}/findings"
    # A failure with no finding at all is kept whole, as nothing else says
    # why it failed; findings only in other files are the gate's.
    if [[ ! -s "${record}/findings" ]] \
      && ! grep -qE ': (warning|error): ' "${record}/output"; then
      cp -- "${record}/output" "${record}/findings"
    fi
  else
    : >"${record}/findings"
  fi
  printf '%s\n' "${status}" >"${record}/status.new"
  mv -- "${record}/status.new" "${record}/status"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start --top "$@"
main "$@"
