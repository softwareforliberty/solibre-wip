# Covers: shared-store R1, R2; two-instances R37
#
# The disk floor against a stand-in `df`, which prints HOST_FREE_KB as the
# host disk's free space, and a stand-in for scripts/instance, which answers
# `floor-df` as a running instance would: DOCKER_FREE_KB as the free space of
# Docker's disk, status 3 when no instance runs (INSTANCE_NONE), another
# status when it fails (INSTANCE_FAILS), and logs every call.

# Each case exports its variables for the script and the stand-ins.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

readonly GB_KB=1048576

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/scripts" "${work}/tmp"
  cp "${BATS_TEST_DIRNAME}/../../scripts/disk-floor.sh" "${work}/scripts/"
  script="${work}/scripts/disk-floor.sh"
  cat >"${work}/bin/df" <<'DF'
#!/bin/sh
printf 'Filesystem 1024-blocks Used Available Capacity Mounted on\n'
printf '/dev/stand-in 999999999 1 %s 1%% /\n' "${HOST_FREE_KB}"
DF
  cat >"${work}/scripts/instance" <<'INSTANCE'
#!/bin/sh
printf '%s\n' "$*" >>"${INSTANCE_LOG}"
[ "$1" = floor-df ] || exit 2
[ -z "${INSTANCE_NONE:-}" ] || exit 3
[ -z "${INSTANCE_FAILS:-}" ] || exit 1
if [ -n "${INSTANCE_HANGS:-}" ]; then
  printf '%s' "$$" >"${work}/instance.pid"
  sleep 30 >/dev/null 2>&1 &
  trap 'kill $!; exit 143' TERM INT
  wait $!
fi
printf 'Filesystem 1024-blocks Used Available Capacity Mounted on\n'
printf 'overlay 999999999 1 %s 1%% /\n' "${DOCKER_FREE_KB}"
INSTANCE
  chmod +x "${work}/bin/df" "${work}/scripts/instance"
  PATH="${work}/bin:${PATH}"
  export INSTANCE_LOG="${work}/instance.log" work
  export TMPDIR="${work}/tmp"
  : >"${INSTANCE_LOG}"
  export HOST_FREE_KB=$((100 * GB_KB))
  export DOCKER_FREE_KB=$((100 * GB_KB))
  unset SOLIBRE_DISK_FLOOR_GB INSTANCE_NONE INSTANCE_FAILS INSTANCE_HANGS
}

teardown() {
  rm -rf "${work}"
}

@test "plenty of space on both disks passes quietly" {
  run --separate-stderr sh "${script}"
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ -z "${stderr}" ]]
}

@test "a host disk under the floor gets the Refusal, rounded down, and asks no instance" {
  HOST_FREE_KB=$((60 * GB_KB - 1))
  run --separate-stderr sh "${script}"
  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == "disk floor: 59 GB free on the host disk, under the floor of 60 GB; free some with make prune-checkouts or make trim-store, or set SOLIBRE_DISK_FLOOR_GB" ]]
  [[ ! -s "${INSTANCE_LOG}" ]]
}

@test "a Docker disk under the floor gets the Refusal naming Docker's disk" {
  DOCKER_FREE_KB=$((12 * GB_KB))
  run --separate-stderr sh "${script}"
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == "disk floor: 12 GB free on Docker's disk, under the floor of 60 GB; free some with make prune-checkouts or make trim-store, or set SOLIBRE_DISK_FLOOR_GB" ]]
}

# Covers: two-instances R5, R37
@test "a Docker disk is measured by one call of the instance, which starts no container" {
  run sh "${script}"
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${INSTANCE_LOG}")" == floor-df ]]
}

# Covers: two-instances R37
@test "with no instance running, only the host disk counts" {
  INSTANCE_NONE=1
  DOCKER_FREE_KB=1
  export INSTANCE_NONE DOCKER_FREE_KB
  run --separate-stderr sh "${script}"
  [[ "${status}" -eq 0 ]]
  [[ -z "${stderr}" ]]
  [[ "$(cat "${INSTANCE_LOG}")" == floor-df ]]
}

# Covers: two-instances R37
@test "a measure that fails any other way is a refusal, not a pass" {
  INSTANCE_FAILS=1
  export INSTANCE_FAILS
  run --separate-stderr sh "${script}"
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == "disk floor: could not measure Docker's disk" ]]
}

@test "SOLIBRE_DISK_FLOOR_GB sets the floor" {
  export SOLIBRE_DISK_FLOOR_GB=200
  run --separate-stderr sh "${script}"
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == "disk floor: 100 GB free on the host disk, under the floor of 200 GB;"* ]]
  export SOLIBRE_DISK_FLOOR_GB=100
  run sh "${script}"
  [[ "${status}" -eq 0 ]]
}

@test "a floor of 0 turns the check off, measuring nothing" {
  export SOLIBRE_DISK_FLOOR_GB=0
  HOST_FREE_KB=0
  export HOST_FREE_KB
  run sh "${script}"
  [[ "${status}" -eq 0 ]]
  [[ ! -s "${INSTANCE_LOG}" ]]
}

@test "any other value of the floor is refused with status 2, asking no instance" {
  local value
  for value in abc '' -1 1.5 '60 GB' 0x10 ' 5'; do
    export SOLIBRE_DISK_FLOOR_GB="${value}"
    run --separate-stderr sh "${script}"
    [[ "${status}" -eq 2 ]]
    [[ -z "${output}" ]]
    [[ "${stderr}" == "disk floor: SOLIBRE_DISK_FLOOR_GB must be a whole number of GB, not '${value}'" ]]
  done
  [[ ! -s "${INSTANCE_LOG}" ]]
}

# Prints what the run left: files under TMPDIR.
leftovers() {
  ls -A "${TMPDIR}"
}

# Covers: shared-store R4, R5
@test "a run that passes leaves no file" {
  run sh "${script}"
  [[ "${status}" -eq 0 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5
@test "a run that fails, by the Refusal or by the measure, leaves no file" {
  HOST_FREE_KB=1
  run sh "${script}"
  [[ "${status}" -eq 1 ]]
  [[ -z "$(leftovers)" ]]
  HOST_FREE_KB=$((100 * GB_KB))
  INSTANCE_FAILS=1
  export INSTANCE_FAILS
  run sh "${script}"
  [[ "${status}" -eq 1 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5, R6
@test "INT and TERM, while the instance measures, end the run with 130 and 143 and leave no file" {
  local signal expected
  export INSTANCE_HANGS=1
  for signal in INT:130 TERM:143; do
    expected="${signal#*:}"
    rm -f "${work}/instance.pid"
    # A background job ignores INT, which a script can't then trap, so the
    # launcher restores it before it starts the script.
    python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' sh "${script}" &
    pid=$!
    while [[ ! -s "${work}/instance.pid" ]]; do sleep 0.1; done
    kill -"${signal%:*}" "${pid}" "$(cat "${work}/instance.pid")"
    status=0
    wait "${pid}" || status=$?
    [[ "${status}" -eq "${expected}" ]]
    [[ -z "$(leftovers)" ]]
  done
}
