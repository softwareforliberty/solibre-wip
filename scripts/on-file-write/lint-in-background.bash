#!/usr/bin/env bash
#
# Task: runs a written file's clang-tidy and keeps its findings in a record
#
# Run clang-tidy, as c++ lint does, on the sources a record names, and keep
# the findings in the files written: the lint that
# scripts/on-file-write/check-one-file.bash starts for each C++ write. It
# runs apart from the write's check, which returns without waiting for it
# (TIDY_ON_WRITE_SECONDS), and the next write's check, or the gate's
# `late c++ lint` check (scripts/on-commit/3-lint/cxx-clang-tidy-late.bash),
# reports what it found.
#
# Usage: scripts/on-file-write/lint-in-background.bash <record>
#
# The record is a folder under build/late-lint/ holding `sources`, the
# sources to lint, one a line, `files`, each written file's SHA-256 and
# path as shasum prints them, and `inputs`, the same for each source, which
# the reader checks too. It writes `findings`, then `status`, the lint's
# exit status, last, so a reader that sees `status` sees every finding, those
# in the headers changed since HEAD among them (W108). A record that also
# holds `whole`, a header's other includers' lint (W105), keeps the findings
# in every file.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=scripts/on-file-write/check-one-file.bash
source "$(dirname -- "${BASH_SOURCE[0]}")/check-one-file.bash"

# How many of its last lines a failure with no finding keeps.
readonly FAILURE_LINES=40

# Prints the C++ headers changed since HEAD: staged, unstaged or new.
changed_headers() {
  {
    git diff --name-only --diff-filter=d HEAD -- '*.h'
    git ls-files --others --exclude-standard -- '*.h'
  } | LC_ALL=C sort -u
}

# Prints each file clang-tidy's output on stdin has a finding in, once, as a
# path from the checkout's root.
finding_files() {
  local line
  local -A seen=()
  local -r finding_re='^([^ :]+):[0-9]+:[0-9]+: (warning|error): '
  while IFS= read -r line; do
    [[ "${line}" =~ ${finding_re} ]] || continue
    line="$(plain_path "${BASH_REMATCH[1]}")"
    [[ -z "${seen[${line}]+set}" ]] || continue
    seen["${line}"]=1
    printf '%s\n' "${line}"
  done
}

# The lock a written file's lint holds while it runs, a folder holding its
# process id: one runs at a time. A write's check no longer waits for its
# lint, so a builder's edits in a row would each start one beside the gate,
# and four lints at once had left a gate's compiles too little memory
# (files-app, 2026-12-27). A header's includers' lint (whole) takes none: it
# is one at a time already.
readonly WRITE_LINT_LOCK="${LATE_LINT_DIR}/write-lint.lock"

# Waits until this lint holds WRITE_LINT_LOCK, taking over one whose holder is
# gone. Fails when a file the record names changes while it waits: its lint
# is out of date, and the write that changed it has started another.
# Arguments:
#   The record's folder.
take_write_lint_turn() {
  local record="$1" holder
  until mkdir -- "${WRITE_LINT_LOCK}" 2>/dev/null; do
    holder="$(cat -- "${WRITE_LINT_LOCK}/pid" 2>/dev/null)" || holder=''
    if { [[ -n "${holder}" ]] && ! kill -0 "${holder}" 2>/dev/null; } \
      || [[ -n "$(find "${WRITE_LINT_LOCK}" -maxdepth 0 -mmin +10 2>/dev/null)" ]]; then
      rm -rf -- "${WRITE_LINT_LOCK}"
      continue
    fi
    shasum -a 256 --status -c -- "${record}/files" 2>/dev/null || return 1
    sleep 0.5
  done
  printf '%s\n' "$$" >"${WRITE_LINT_LOCK}/pid"
}

# Gives WRITE_LINT_LOCK up, when this lint holds it.
give_write_lint_turn() {
  [[ "$(cat -- "${WRITE_LINT_LOCK}/pid" 2>/dev/null)" != "$$" ]] \
    || rm -rf -- "${WRITE_LINT_LOCK}"
}

main() {
  local record="$1" status=0
  local -a sources files
  cd -- "$(git rev-parse --show-toplevel)"
  if [[ ! -e "${record}/whole" ]]; then
    take_write_lint_turn "${record}" || return 0
  fi
  mapfile -t sources <"${record}/sources"
  mapfile -t files < <(cut -d ' ' -f 3- -- "${record}/files")
  instance::open command || return
  # shellcheck disable=SC2034 # The gate's dev, sourced above, reads it.
  RUN_OPENED=1
  cxx_lint_files "${sources[@]}" >"${record}/output" 2>&1 || status=$?
  # An includers' lint keeps the findings in every file (W105); a written
  # file's, those in the headers changed since HEAD too: a new header no
  # build has read yet is linted only through such a source (W108).
  if ((status != 0)) && [[ -e "${record}/whole" ]]; then
    mapfile -t files < <(finding_files <"${record}/output")
  elif ((status != 0)); then
    mapfile -t -O "${#files[@]}" files < <(changed_headers)
  fi
  if ((status != 0)); then
    findings_in "${files[@]}" <"${record}/output" >"${record}/findings"
    # A failure with no finding at all keeps the end of its output, as
    # nothing else says why it failed; findings only in other files are
    # the gate's. The whole output stays in the record.
    if [[ ! -s "${record}/findings" ]] \
      && ! grep -qE ': (warning|error): ' "${record}/output"; then
      {
        tail -n "${FAILURE_LINES}" -- "${record}/output"
        printf '(the last %d lines; all of it in %s/output)\n' \
          "${FAILURE_LINES}" "${record}"
      } >"${record}/findings"
    fi
  else
    : >"${record}/findings"
  fi
  printf '%s\n' "${status}" >"${record}/status.new"
  mv -- "${record}/status.new" "${record}/status"
  give_write_lint_turn
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start --top "$@"
main "$@"
