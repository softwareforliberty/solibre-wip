# Covers: gate-speed R1; gate-speed-2 R2

# The gate's modes: with no argument the commit's run, --all every check on
# every file, --static the checks without the unit tests, and --only <name>
# the one check named, for vibes' rules-bite.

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

# Covers: shared-store R47
@test "no mode fetches the vendor sources up front: the first container that mounts them does" {
  run declare -F fetches_vendor
  [[ "${status}" -ne 0 ]]
  run grep -c "make -s vendor" scripts/check
  [[ "${output}" -eq 0 ]]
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
  [[ "${output}" == *'usage: scripts/check [--all | --static | --only <name>]'* ]]
}

@test "two arguments fail with the usage" {
  run read_mode --all --static
  [[ "${status}" -eq 2 ]]
}

@test "--only runs as --all would, but only the check named" {
  read_mode --only 'shell lint'
  [[ "${GATE_MODE}" == all ]]
  [[ "${ONLY_CHECK}" == 'shell lint' ]]
}

@test "--only with no name, an empty one or more fails with the usage" {
  run read_mode --only
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *'usage: scripts/check [--all | --static | --only <name>]'* ]]
  run read_mode --only ''
  [[ "${status}" -eq 2 ]]
  run read_mode --only a b
  [[ "${status}" -eq 2 ]]
}

@test "with --only, check runs the check named and skips every other" {
  read_mode --only wanted
  failed=()
  check other false >"${BATS_TEST_TMPDIR}/out"
  check wanted true >>"${BATS_TEST_TMPDIR}/out"
  [[ "${#failed[@]}" -eq 0 ]]
  run grep -q 'other' "${BATS_TEST_TMPDIR}/out"
  [[ "${status}" -ne 0 ]]
  grep -q 'ok: wanted' "${BATS_TEST_TMPDIR}/out"
  only_check_ran
}

@test "with --only, background skips every check but the one named" {
  read_mode --only wanted
  failed=()
  background other false >/dev/null
  # shellcheck disable=SC2154 # The gate sets it.
  [[ "${#background_names[@]}" -eq 0 ]]
  run only_check_ran
  [[ "${status}" -ne 0 ]]
  background wanted true >/dev/null
  finish_background >/dev/null
  rm -rf -- "${BACKGROUND_DIR}"
  [[ "${#failed[@]}" -eq 0 ]]
  only_check_ran
}

@test "with --only, a name no check has exits 2 and says so" {
  read_mode --only missing
  failed=()
  check other true >/dev/null
  run only_check_ran
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == 'no check named missing' ]]
}

@test "without --only, every check runs" {
  read_mode
  failed=()
  check one true >"${BATS_TEST_TMPDIR}/out"
  check two true >>"${BATS_TEST_TMPDIR}/out"
  grep -q 'ok: one' "${BATS_TEST_TMPDIR}/out"
  grep -q 'ok: two' "${BATS_TEST_TMPDIR}/out"
}

# Covers: two-instances R5, R12
@test "a run opens the checkout's instance once, after the disk floor and the copy's times" {
  # shellcheck disable=SC2329 # main calls these.
  disk_floor() { echo disk_floor >>"${BATS_TEST_TMPDIR}/calls"; }
  # shellcheck disable=SC2329
  take_checkout_times() { echo take_checkout_times >>"${BATS_TEST_TMPDIR}/calls"; }
  # shellcheck disable=SC2329
  instance::open() { echo "open $*" >>"${BATS_TEST_TMPDIR}/calls"; }
  # shellcheck disable=SC2329 # The listing of shell files is a step.
  instance::step() { :; }
  run main --only 'no such check'
  [[ "${status}" -eq 2 ]]
  [[ "$(cat "${BATS_TEST_TMPDIR}/calls")" == 'disk_floor
take_checkout_times
open run' ]]
}

@test "a run that cannot open its instance ends there, with its status" {
  # shellcheck disable=SC2329 # main calls these.
  disk_floor() { :; }
  # shellcheck disable=SC2329
  take_checkout_times() { :; }
  # shellcheck disable=SC2329
  instance::open() { return 7; }
  # shellcheck disable=SC2329
  instance::step() { echo step >>"${BATS_TEST_TMPDIR}/steps"; }
  run main --all
  [[ "${status}" -eq 7 ]]
  [[ ! -e "${BATS_TEST_TMPDIR}/steps" ]]
}

@test "no check builds an image or keeps an image's name: the instance's open does" {
  run declare -F build_image image_ready
  [[ "${status}" -ne 0 ]]
  [[ -z "${IMAGE+set}" ]]
}
