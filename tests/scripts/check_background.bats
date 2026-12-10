# Covers: test-scaffolding R7

# The gate's checks, in the foreground and the background: each prints its
# start and end lines with the date and time, and a check whose process dies
# without leaving its outcome must still fail the gate.

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  failed=()
  # shellcheck disable=SC2034 # The gate reads it.
  RUN_OPENED=1
  # A line's date and time, as `date '+%F %T'` prints them.
  STAMP='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'
}

teardown() {
  rm -rf -- "${BACKGROUND_DIR}"
}

@test "a background check that ends non-zero without a word fails" {
  # The outcome file can't be opened, so the check's subshell ends at once.
  mkdir "${BACKGROUND_DIR}/silent.out"

  background silent true
  finish_background >"${BATS_TEST_TMPDIR}/out"

  [[ " ${failed[*]} " == *" silent "* ]]
  grep -q 'silent failed' "${BATS_TEST_TMPDIR}/out"
}

@test "a passing background check prints its start when started and ok when finished" {
  background fine true >"${BATS_TEST_TMPDIR}/started"
  finish_background >"${BATS_TEST_TMPDIR}/finished"

  [[ "${#failed[@]}" -eq 0 ]]
  grep -Eq "^${STAMP} start: fine$" "${BATS_TEST_TMPDIR}/started"
  # A whole number of seconds: the shell's clock may tick over even during
  # `true`.
  grep -Eq "^${STAMP} ok: fine \([0-9]+ s\)$" "${BATS_TEST_TMPDIR}/finished"
  # shellcheck disable=SC2154 # The gate's step-times.sh sets it.
  [[ "${step_seconds[fine]}" =~ ^[0-9]+$ ]]
}

@test "a background check that reports its own failure fails" {
  background broken false
  finish_background >"${BATS_TEST_TMPDIR}/out"

  [[ " ${failed[*]} " == *" broken "* ]]
  grep -Eq "^${STAMP} ==> broken failed \([0-9]+ s\):$" "${BATS_TEST_TMPDIR}/out"
}

@test "a check prints its start, then ok with its seconds, which it keeps" {
  check quick true >"${BATS_TEST_TMPDIR}/out"

  mapfile -t lines <"${BATS_TEST_TMPDIR}/out"
  [[ "${lines[0]}" =~ ^${STAMP}\ start:\ quick$ ]]
  [[ "${lines[1]}" =~ ^${STAMP}\ ok:\ quick\ \([0-9]+\ s\)$ ]]
  [[ "${step_seconds[quick]}" =~ ^[0-9]+$ ]]
}

@test "a failed check ends with its seconds, then its output" {
  check broken sh -c 'echo why; exit 1' >"${BATS_TEST_TMPDIR}/out"

  mapfile -t lines <"${BATS_TEST_TMPDIR}/out"
  [[ "${lines[1]}" =~ ^${STAMP}\ ==\>\ broken\ failed\ \([0-9]+\ s\):$ ]]
  [[ "${lines[2]}" == why ]]
  [[ " ${failed[*]} " == *" broken "* ]]
}

@test "a passing check prints the time lines of the steps inside it before its end" {
  check outer step::timed inner true >"${BATS_TEST_TMPDIR}/out"

  mapfile -t lines <"${BATS_TEST_TMPDIR}/out"
  [[ "${lines[1]}" =~ ^\ \ ${STAMP}\ start:\ inner$ ]]
  [[ "${lines[2]}" =~ ^\ \ ${STAMP}\ ok:\ inner\ \([0-9]+\ s\)$ ]]
  [[ "${lines[3]}" =~ ^${STAMP}\ ok:\ outer\ \([0-9]+\ s\)$ ]]
}
