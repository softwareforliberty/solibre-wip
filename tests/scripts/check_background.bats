# Covers: test-scaffolding R7

# The gate's background checks: a check whose process dies without leaving its
# outcome must still fail the gate.

setup() {
  # shellcheck source=/dev/null
  source scripts/check
  failed=()
}

@test "a background check that ends non-zero without a word fails" {
  # The outcome file can't be opened, so the check's subshell ends at once.
  mkdir "${BACKGROUND_DIR}/silent.out"

  background silent true
  finish_background >"${BATS_TEST_TMPDIR}/out"

  [[ " ${failed[*]} " == *" silent "* ]]
  grep -q 'silent failed' "${BATS_TEST_TMPDIR}/out"
}

@test "a passing background check prints ok and does not fail" {
  background fine true
  finish_background >"${BATS_TEST_TMPDIR}/out"

  [[ "${#failed[@]}" -eq 0 ]]
  grep -q '^ok: fine$' "${BATS_TEST_TMPDIR}/out"
}

@test "a background check that reports its own failure fails" {
  background broken false
  finish_background >"${BATS_TEST_TMPDIR}/out"

  [[ " ${failed[*]} " == *" broken "* ]]
}
