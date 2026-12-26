#!/usr/bin/env bash
#
# Task: runs clang-tidy on the C++ files named, or changed, as c++ lint does
#
# Run clang-tidy on C++ files as the gate's `c++ lint` runs it: each source
# with its program's flags, in the checkout's build tree, skipping a source
# that was clean before with the same inputs, by content, as every run of the
# gate does, a full run too (lint-test-caches R1). A header named stands for
# the sources the last build compiled with it, from the build's .d files, as
# clang-tidy reports a header's findings only through a source that includes
# it. With no file named it lints the C++ files changed since HEAD, staged,
# unstaged or new. Run it before committing, so a finding shows in a minute
# rather than at the end of a gate run, or in an 18-minute `--only "c++ lint"`.
# The gate still lints every source.
#
# When:    by hand, to lint C++ files as the gate's c++ lint does.
# How:     run (bash).
# Started: a person or agent while working.
#
# Usage: scripts/by-hand/run-clang-tidy-on-files.sh [<file.cc|file.h>...]
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=/dev/null # The gate's functions, checked with it.
source "$(dirname -- "${BASH_SOURCE[0]}")/../on-commit/gate.bash"

die() {
  printf 'tidy-one: %s\n' "$1" >&2
  script_log_reason "$1"
  exit 2
}

# Prints the C++ files changed since HEAD: staged, unstaged and new.
changed_cxx_files() {
  {
    git diff --name-only --diff-filter=d HEAD -- '*.cc' '*.h'
    git ls-files --others --exclude-standard -- '*.cc' '*.h'
  } | LC_ALL=C sort -u
}

main() {
  local files=() file
  if (($# == 0)); then
    mapfile -t files < <(changed_cxx_files)
    if ((${#files[@]} == 0)); then
      printf 'tidy-one: no C++ file changed since HEAD\n'
      return 0
    fi
  else
    files=("$@")
  fi
  local sources=() headers=()
  for file in "${files[@]}"; do
    [[ -f "${file}" ]] || die "no file ${file}"
    case "${file}" in
      *.cc) sources+=("${file}") ;;
      *.h) headers+=("${file}") ;;
      *) die "not a C++ source or header: ${file}" ;;
    esac
  done
  set_names
  instance::open command || exit
  # shellcheck disable=SC2034 # The gate's dev_obj, sourced above, reads it.
  RUN_OPENED=1
  if ((${#headers[@]} > 0)); then
    local includers=() header
    mapfile -t includers < <(cxx_includers_of "${headers[@]}")
    # Headers no build has read yet, by the sources that name them (W108).
    if ((${#includers[@]} == 0)); then
      for header in "${headers[@]}"; do
        mapfile -t -O "${#includers[@]}" includers \
          < <(cxx_includers_by_name "${header}")
      done
    fi
    printf 'tidy-one: %d header(s) -> %d source(s) that include them\n' \
      "${#headers[@]}" "${#includers[@]}"
    ((${#includers[@]} > 0)) || printf '%s\n' \
      'tidy-one: no source includes the headers' >&2
    sources+=("${includers[@]}")
  fi
  local lint=()
  mapfile -t lint < <(cxx_host_only "${sources[@]}")
  ((${#lint[@]} > 0)) || return 0
  printf 'tidy-one: linting %d source(s)\n' "${#lint[@]}"
  cxx_lint_files "${lint[@]}"
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  cd -- "$(git rev-parse --show-toplevel)"
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start "$@"
  main "$@"
fi
