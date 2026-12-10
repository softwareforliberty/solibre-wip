# Covers: gate-speed R15; two-instances R5, R19, R43
#
# What a check runs through, now that no check starts a container to be named
# after it (two-instances R5, R43 replacing gate-speed R15): dev is a plain
# step of the run, dev_obj an obj step, and trim_store a store step. A stand-in
# for Instance's step prints the words of each.

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  # shellcheck disable=SC2329 # The gate's functions call it.
  instance::step() { printf 'step %s\n' "$*"; }
  unset SOLIBRE_STORE_CAP_GB
  # shellcheck disable=SC2034 # The gate's steps read it.
  RUN_OPENED=1
}

@test "dev runs its command as a plain step" {
  run dev shfmt -d a.sh
  [[ "${output}" == 'step plain -- shfmt -d a.sh' ]]
}

@test "dev_obj runs its command as an obj step, which has the build tree, the store and the tidy cache" {
  run dev_obj make -s _headers
  [[ "${output}" == 'step obj -- make -s _headers' ]]
}

@test "a check's step is named after nothing: no step has a container name" {
  run check 'config compile-fail cases' dev_obj true
  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ \]\ ok:\ config\ compile-fail\ cases\ \([0-9]+\ s\)$ ]]
  failing() { dev_obj true && return 1; }
  run check 'C++ lint' failing
  [[ "${output}" == *'step obj -- true'* ]]
  [[ "${output}" != *--name* ]]
}

@test "the store's cap goes into an obj step when it is set, even when it is empty" {
  SOLIBRE_STORE_CAP_GB=7 run dev_obj true
  [[ "${output}" == 'step obj --env SOLIBRE_STORE_CAP_GB=7 -- true' ]]
  SOLIBRE_STORE_CAP_GB='' run dev_obj true
  [[ "${output}" == 'step obj --env SOLIBRE_STORE_CAP_GB= -- true' ]]
}

@test "the store is trimmed by a store step, which carries the cap when it is set" {
  run trim_store
  [[ "${output}" == 'step store -- /opt/solibre-python/bin/python -m tools.store --store /store trim' ]]
  SOLIBRE_STORE_CAP_GB=7 run trim_store
  [[ "${output}" == 'step store --env SOLIBRE_STORE_CAP_GB=7 -- /opt/solibre-python/bin/python -m tools.store --store /store trim' ]]
}

# Covers: shared-tidy-cache R1; shared-store R48
@test "the clang-tidy cache is the store's tidy-cache folder, which an obj step mounts at /tidy-cache" {
  [[ "${TIDY_CACHE}" == /tidy-cache ]]
  run dev_obj true
  [[ "${output}" != *-v* && "${output}" != *--mount* ]]
}
