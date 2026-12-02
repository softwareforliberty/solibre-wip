# Covers: gate-speed R1; gate-speed-2 R2

# The gate's modes: with no argument the commit's run, --all every check on
# every file, and --static the checks without the unit tests.

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
}

@test "no argument is the commit's run, which runs the unit tests" {
  read_mode
  [[ "${GATE_MODE}" == commit ]]
  runs_unit_tests
}

@test "--all runs everything, the unit tests too" {
  read_mode --all
  [[ "${GATE_MODE}" == all ]]
  runs_unit_tests
}

@test "only --all fetches the vendor sources first" {
  read_mode --all
  fetches_vendor
  read_mode
  run fetches_vendor
  [[ "${status}" -ne 0 ]]
  read_mode --static
  run fetches_vendor
  [[ "${status}" -ne 0 ]]
}

@test "--static runs no unit tests" {
  read_mode --static
  [[ "${GATE_MODE}" == static ]]
  run runs_unit_tests
  [[ "${status}" -ne 0 ]]
}

@test "an unknown argument fails with the usage" {
  run read_mode --everything
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *'usage: scripts/check [--all | --static]'* ]]
}

@test "two arguments fail with the usage" {
  run read_mode --all --static
  [[ "${status}" -eq 2 ]]
}
