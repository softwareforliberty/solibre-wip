# Covers: two-instances R25, R43

# The `sandbox` check: the host's bats-core runs tests/host, which start the
# image's sandbox tests in the checkout's container and the shared one. It is
# in a full run (scripts/check --all, so check-all and the audit), never in
# the commit's run, and without bats on the PATH it fails, saying how to get
# it, while the other checks go on.

bats_require_minimum_version 1.5.0

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  mkdir -p "${BATS_TEST_TMPDIR}/bin"
  # shellcheck disable=SC2034 # The gate's functions read them.
  INSTANCE_CONTAINER=checkout-container
}

# Puts a bats on the PATH that prints its arguments and the two containers it
# was given.
stand_in_bats() {
  # shellcheck disable=SC2016 # The stand-in's shell expands these.
  printf '#!/bin/sh\nprintf "%%s %%s %%s\\n" "$*" "${SOLIBRE_INSTANCE_CONTAINER-}" "${SOLIBRE_SHARED_CONTAINER-}"\n' \
    >"${BATS_TEST_TMPDIR}/bin/bats"
  chmod +x "${BATS_TEST_TMPDIR}/bin/bats"
  PATH="${BATS_TEST_TMPDIR}/bin:${PATH}"
}

@test "the host's bats runs tests/host with the two containers named" {
  stand_in_bats
  run sandbox_tests
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "tests/host checkout-container ${SHARED_CONTAINER}" ]]
}

@test "with no bats on the PATH the check fails and says how to get it" {
  # A PATH with nothing on it: the image keeps its bats in /usr/bin.
  PATH="${BATS_TEST_TMPDIR}/bin" run sandbox_tests
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == 'bats-core not found: brew install bats-core' ]]
}

# Stands in for everything main does around its checks, and records the name
# of each check and of each instance it opens.
stand_in_main() {
  # shellcheck disable=SC2329 # main calls these.
  disk_floor() { :; }
  # shellcheck disable=SC2329
  take_checkout_times() { :; }
  # shellcheck disable=SC2329
  instance::open() { echo "open $*" >>"${BATS_TEST_TMPDIR}/calls"; }
  # shellcheck disable=SC2329
  instance::step() { :; }
  # shellcheck disable=SC2329
  check() {
    runs_check "$1" || return 0
    open_run
    echo "check $1" >>"${BATS_TEST_TMPDIR}/calls"
  }
  # shellcheck disable=SC2329
  background() { :; }
  # shellcheck disable=SC2329
  finish_background() { :; }
  # shellcheck disable=SC2329
  step::print_slowest() { :; }
}

@test "a full run runs the sandbox check, with the shared instance open for it" {
  stand_in_main
  run main --all
  grep -qx 'check sandbox' "${BATS_TEST_TMPDIR}/calls"
  grep -qx 'open shared' "${BATS_TEST_TMPDIR}/calls"
  [[ "$(grep -n '^open run' "${BATS_TEST_TMPDIR}/calls" | cut -d: -f1)" -lt "$(grep -n '^open shared' "${BATS_TEST_TMPDIR}/calls" | cut -d: -f1)" ]]
}

@test "the commit's run and the static run run no sandbox check and open no shared instance" {
  stand_in_main
  run main
  run main --static
  run ! grep -qx -e 'check sandbox' -e 'open shared' "${BATS_TEST_TMPDIR}/calls"
}

@test "--only runs the sandbox check alone when it is named, and opens the shared instance for it only" {
  stand_in_main
  run main --only sandbox
  grep -qx 'open shared' "${BATS_TEST_TMPDIR}/calls"
  : >"${BATS_TEST_TMPDIR}/calls"
  run main --only 'shell lint'
  run ! grep -qx 'open shared' "${BATS_TEST_TMPDIR}/calls"
}
