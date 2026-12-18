# shellcheck shell=bash
#
# The full-run pass (gate-speed-3 R18 to R20): the store's entry saying that a
# full run passed every check on a clean checkout of one tree. The gate leaves
# it and the audit looks it up, so this is the one place that knows a clean
# tree, the pass's tag and the store steps.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced.
# Used by: scripts/on-commit/gate.bash (writes the pass after a clean --all) and
#          scripts/on-audit/audit.bash (skips its gate step when one exists).
#
# Needs Instance's library sourced, and VENV and STORE set to the step's
# Python folder and the store's path in a step.
#
# Usage: . scripts/lib/passed-full-run-record.sh
#
# Guides: languages/BASH

# Runs in a store step with the tree: forms the pass's key from the tag and the
# tree, and records it with the tree in a file called `tree`.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly _FULL_RUN_PASS_RECORD='set -eu
  tree="$1"
  key="$("${VENV}/python" -m tools.store --store "${STORE}" records key \
    --text full-run-pass --text "${tree}")"
  scratch="$(mktemp -d)"
  printf "%s\n" "${tree}" >"${scratch}/tree"
  "${VENV}/python" -m tools.store --store "${STORE}" records pass \
    --key "${key}" --file "${scratch}/tree"
  rm -rf "${scratch}"'

# Runs in a store step with the tree: succeeds when the record under the pass's
# key holds that tree.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly _FULL_RUN_PASS_FOUND='set -eu
  tree="$1"
  key="$("${VENV}/python" -m tools.store --store "${STORE}" records key \
    --text full-run-pass --text "${tree}")"
  file="$("${VENV}/python" -m tools.store --store "${STORE}" records file \
    "${key}" tree)"
  [ -n "${file}" ]
  [ "$(cat "${file}")" = "${tree}" ]'

#######################################
# Prints HEAD's tree id when the checkout is clean, and nothing when it isn't.
# Outputs:
#   The 40-hex tree id, or nothing.
#######################################
full_run_pass::clean_tree() {
  [[ -z "$(git status --porcelain)" ]] || return 0
  git rev-parse 'HEAD^{tree}'
}

#######################################
# Records the pass for a tree, in one store step.
# Arguments:
#   The tree id.
# Returns:
#   The step's status.
#######################################
full_run_pass::record() {
  instance::step store -- env VENV="${VENV}" STORE="${STORE}" \
    sh -c "${_FULL_RUN_PASS_RECORD}" sh "$1"
}

#######################################
# Succeeds when the store holds the pass for a tree, in one store step; fails
# when it doesn't, and when the step does.
# Arguments:
#   The tree id.
#######################################
full_run_pass::found() {
  instance::step store -- env VENV="${VENV}" STORE="${STORE}" \
    sh -c "${_FULL_RUN_PASS_FOUND}" sh "$1"
}
