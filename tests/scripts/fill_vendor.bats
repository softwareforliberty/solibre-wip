# Covers: shared-store R4, R5, R11, R12, R13, R47; two-instances R5, R7
#
# The vendor fill is one `vendor` step of the checkout's instance, whose open
# fills what the store lacks (tests/scripts/instance_vendor.bats tests that).
# Here the script against a stand-in `instance`, which logs its arguments and
# exits with INSTANCE_STATUS.

# shellcheck disable=SC2016 # The stand-in's text is for its own shell.
bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/scripts"
  cp "${BATS_TEST_DIRNAME}/../../scripts/fill-vendor.sh" "${work}/scripts/"
  printf '#!/bin/sh\nprintf "%%s\\n" "$*" >>"${INSTANCE_LOG}"\nexit "${INSTANCE_STATUS:-0}"\n' \
    >"${work}/scripts/instance"
  chmod +x "${work}/scripts/instance"
  export INSTANCE_LOG="${work}/instance.log"
  : >"${INSTANCE_LOG}"
  unset INSTANCE_STATUS
}

teardown() {
  rm -rf "${work}"
}

@test "the fill is one vendor step of the instance, which runs true" {
  run sh "${work}/scripts/fill-vendor.sh"

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${INSTANCE_LOG}")" == "step vendor -- true" ]]
}

@test "a fill that fails fails the script with the step's status" {
  INSTANCE_STATUS=3 run sh "${work}/scripts/fill-vendor.sh"

  [[ "${status}" -eq 3 ]]
}

@test "any argument is a usage error, and no step runs" {
  run --separate-stderr sh "${work}/scripts/fill-vendor.sh" vendor/a vendor/a@1-0

  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == "usage: fill-vendor.sh" ]]
  [[ ! -s "${INSTANCE_LOG}" ]]
}

@test "the script names no container, volume, mount or image" {
  run grep -nE 'docker|-os-|--mount|volume|cleanup' "${BATS_TEST_DIRNAME}/../../scripts/fill-vendor.sh"

  [[ "${status}" -eq 1 ]]
}
