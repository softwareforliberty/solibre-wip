# Covers: gate-speed R15
#
# The gate names each container it starts after the check it runs for:
# myfoss-os-check-<check>-<detail>-p<pid><suffix>. A stand-in docker prints
# each command line.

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
  # shellcheck disable=SC2016 # The stand-in's shell expands it.
  printf '#!/bin/sh\nprintf "%%s\\n" "$*"\n' >"${BATS_TEST_TMPDIR}/bin/docker"
  chmod +x "${BATS_TEST_TMPDIR}/bin/docker"
  # shellcheck disable=SC2030,SC2031 # This test's own PATH.
  PATH="${BATS_TEST_TMPDIR}/bin:${PATH}"
  # shellcheck disable=SC2034 # The gate's functions read these.
  IMAGE=the-image CHECKOUT_SUFFIX=-abc123 OBJ_VOLUME=obj CCACHE_VOLUME=cc
  # shellcheck disable=SC2329 # dev_obj calls it.
  vendor_mounts() { :; }
  # shellcheck disable=SC2329 # dev_obj calls it.
  vendor_ready() { :; }
}

@test "a check's container is named after the check, the gate's pid and the suffix" {
  run check 'config compile-fail cases' dev_obj true
  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ \]\ ok:\ config\ compile-fail\ cases\ \([0-9]+\ s\)$ ]]
  # check prints a command's output only when it fails.
  failing() { dev_obj true && return 1; }
  run check 'C++ lint' failing
  [[ "${output}" == *" --name myfoss-os-check-cpp-lint-p$$-abc123 "* ]]
}

@test "a container started outside any check is named after the gate alone" {
  run dev_obj true
  [[ "${output}" == *" --name myfoss-os-check-p$$-abc123 "* ]]
}

# Covers: shared-tidy-cache R1; shared-store R48
@test "a build container mounts the store's tidy-cache folder, writable, at /tidy-cache" {
  run dev_obj true
  [[ "${output}" == *" --mount type=volume,src=myfoss-os-store,dst=/tidy-cache,volume-subpath=tidy-cache "* ]]
  [[ "${output}" != *myfoss-os-tidy-cache* ]]
}

@test "each bats job's container is named after the check, its file and its shard" {
  # shellcheck disable=SC2034 # bats_file_jobs reads it.
  local CHECK_NAME='shell tests'
  [[ "$(bats_file_jobs tests/scripts/make_noop_build.bats | tr '\0' '|')" == "--name myfoss-os-check-shell-tests-make_noop_build-1of2-p$$-abc123 -e BATS_SHARD=1/2 "* ]]
}
