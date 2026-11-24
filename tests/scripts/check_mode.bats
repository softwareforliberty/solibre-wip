# Covers: gate-speed R1

# The gate's modes: with no argument the commit's run, --all every check on
# every file, and --static the checks without the tests.

setup() {
  # shellcheck source=/dev/null
  source scripts/check
}

@test "no argument is the commit's run, which runs the tests" {
  read_mode
  [[ "${GATE_MODE}" == commit ]]
  runs_tests
}

@test "--all runs everything, the tests too" {
  read_mode --all
  [[ "${GATE_MODE}" == all ]]
  runs_tests
}

@test "--static runs no tests" {
  read_mode --static
  [[ "${GATE_MODE}" == static ]]
  run runs_tests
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
