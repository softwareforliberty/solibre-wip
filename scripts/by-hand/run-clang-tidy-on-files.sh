#!/usr/bin/env bash
#
# Task: runs clang-tidy on the C++ sources named, as the gate's c++ lint does
#
# Run clang-tidy on the C++ sources named, as the gate's `c++ lint` runs it:
# each with its program's flags, in the checkout's build tree, skipping a
# source that was clean before with the same inputs, by content, as every run
# of the gate does, a full run too (lint-test-caches R1). Run it on the
# sources a change touched before committing, so a finding shows in seconds
# rather than at the end of a gate run. The gate still lints every source.
#
# When:    by hand, to lint C++ files as the gate's c++ lint does.
# How:     run (bash).
# Started: a person or agent while working.
#
# Usage: scripts/by-hand/run-clang-tidy-on-files.sh <file.cc>...
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=/dev/null # The gate's functions, checked with it.
source "$(dirname -- "${BASH_SOURCE[0]}")/../on-commit/gate.bash"

readonly TIDY_ONE_USAGE='usage: scripts/by-hand/run-clang-tidy-on-files.sh <file.cc>...'

die() {
  printf 'tidy-one: %s\n' "$1" >&2
  script_log_reason "$1"
  exit 2
}

main() {
  if (($# == 0)); then
    printf '%s\n' "${TIDY_ONE_USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    script_fail 'no source named' 2
  fi
  local file
  for file; do
    [[ "${file}" == *.cc ]] || die "not a C++ source: ${file}"
    [[ -f "${file}" ]] || die "no file ${file}"
  done
  set_names
  instance::open command || exit
  # shellcheck disable=SC2034 # The gate's dev_obj, sourced above, reads it.
  RUN_OPENED=1
  cxx_lint_files "$@"
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  cd -- "$(git rev-parse --show-toplevel)"
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start "$@"
  main "$@"
fi
