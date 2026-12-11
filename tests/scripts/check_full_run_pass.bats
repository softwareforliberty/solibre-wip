# Covers: gate-speed-3 R18, R11
#
# The gate's variables are set for the function the cases run.
# shellcheck disable=SC2034,SC2329

bats_require_minimum_version 1.5.0

# scripts/check leaves a full-run pass only when every condition of R18 holds:
# a full run without --only, outside a gate copy, nothing failed, and a checkout
# clean when it started and when it ended with the same tree. Each case breaks
# one condition and none is removed.

START=1111111111111111111111111111111111111111

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  calls="${BATS_TEST_TMPDIR}/calls"
  : >"${calls}"
  # A run that holds every condition.
  GATE_MODE=all
  ONLY_CHECK=''
  CHECKOUT_KIND=check-all
  failed=()
  NOW_TREE="${START}"
  RECORD_FAILS=''
  # Stand-ins for the pass library, in place of the ones scripts/check sourced.
  full_run_pass::clean_tree() {
    printf '%s' "${NOW_TREE}"
  }
  full_run_pass::record() {
    echo "record $1" >>"${calls}"
    [[ -z "${RECORD_FAILS}" ]]
  }
}

@test "a passing full run on an unchanged clean tree records the pass for that tree" {
  run leave_full_run_pass "${START}"
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${calls}")" == "record ${START}" ]]
}

@test "a failed check leaves no pass" {
  failed=('shell lint')
  run leave_full_run_pass "${START}"
  [[ ! -s "${calls}" ]]
}

@test "a run of --only leaves no pass" {
  ONLY_CHECK='shell lint'
  run leave_full_run_pass "${START}"
  [[ ! -s "${calls}" ]]
}

@test "a commit run and a static run leave no pass" {
  GATE_MODE=commit
  run leave_full_run_pass "${START}"
  GATE_MODE=static
  run leave_full_run_pass "${START}"
  [[ ! -s "${calls}" ]]
}

@test "a run in a gate copy leaves no pass" {
  CHECKOUT_KIND=gate
  run leave_full_run_pass "${START}"
  [[ ! -s "${calls}" ]]
}

@test "a checkout that was not clean at the start leaves no pass" {
  run leave_full_run_pass ''
  [[ ! -s "${calls}" ]]
}

@test "a checkout that is not clean at the end leaves no pass" {
  NOW_TREE=''
  run leave_full_run_pass "${START}"
  [[ ! -s "${calls}" ]]
}

@test "a checkout whose tree changed during the run leaves no pass" {
  NOW_TREE=2222222222222222222222222222222222222222
  run leave_full_run_pass "${START}"
  [[ ! -s "${calls}" ]]
}

@test "a pass that can't be recorded says so and does not fail the run" {
  RECORD_FAILS=1
  run leave_full_run_pass "${START}"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'could not record the full-run pass'* ]]
}

# Stands in for everything main does around its checks, and logs the order of
# the pass library's calls and of the end of the checks.
stand_in_main() {
  disk_floor() { :; }
  take_checkout_times() { :; }
  instance::open() { :; }
  instance::step() { :; }
  check() { :; }
  background() { :; }
  finish_background() { echo 'finish_background' >>"${calls}"; }
  step::print_slowest() { :; }
  # The first call is main's, before the checks; a later one sees the tree
  # TREE_AT_END names.
  full_run_pass::clean_tree() {
    echo 'clean_tree' >>"${calls}"
    if (($(grep -c '^clean_tree$' "${calls}") > 1)); then
      printf '%s' "${TREE_AT_END}"
    else
      printf '%s' "${START}"
    fi
  }
}

@test "main --all takes the tree before the checks and records it once, after they end" {
  stand_in_main
  TREE_AT_END="${START}"
  run main --all
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${calls}")" == "$(printf 'clean_tree\nfinish_background\nclean_tree\nrecord %s' "${START}")" ]]
}

@test "main --all records no pass when the tree changed during the run" {
  stand_in_main
  TREE_AT_END=2222222222222222222222222222222222222222
  run main --all
  [[ "${status}" -eq 0 ]]
  run ! grep -q '^record' "${calls}"
  grep -qx finish_background "${calls}"
}
