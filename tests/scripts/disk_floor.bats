# Covers: shared-store R1, R2
#
# The disk floor against a stand-in `df`, which prints HOST_FREE_KB as the
# host disk's free space, and a stand-in `docker`, which says whether the
# image exists (IMAGE_MISSING), prints DOCKER_FREE_KB as the free space of
# Docker's disk for `docker run`, and logs every call.

# Each case exports its variables for the script and the stand-ins.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

readonly GB_KB=1048576

setup() {
  work="$(mktemp -d)"
  script="${BATS_TEST_DIRNAME}/../../scripts/disk-floor.sh"
  mkdir -p "${work}/bin"
  cat >"${work}/bin/df" <<'DF'
#!/bin/sh
printf 'Filesystem 1024-blocks Used Available Capacity Mounted on\n'
printf '/dev/stand-in 999999999 1 %s 1%% /\n' "${HOST_FREE_KB}"
DF
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
printf '%s\n' "$*" >>"${DOCKER_LOG}"
case "$1 $2" in
  "image inspect") [ -z "${IMAGE_MISSING:-}" ] ;;
  "run --rm")
    # The container exists while the command runs, and goes with it (--rm),
    # unless the client is killed, which leaves it.
    for arg; do name=${arg}; [ "${prev:-}" != --name ] || break; prev=${arg}; done
    : >"${CONTAINERS_DIR}/${name}"
    if [ -n "${DOCKER_RUN_HANGS:-}" ]; then
      printf '%s' "$$" >"${work}/docker.pid"
      sleep 30 >/dev/null 2>&1 &
      trap 'kill $!; exit 143' TERM INT
      wait $!
    fi
    [ -z "${DOCKER_RUN_FAILS:-}" ] || exit 1
    printf 'Filesystem 1024-blocks Used Available Capacity Mounted on\n'
    printf 'overlay 999999999 1 %s 1%% /\n' "${DOCKER_FREE_KB}"
    rm -f "${CONTAINERS_DIR}/${name}" ;;
  "container ls") ls "${CONTAINERS_DIR}" ;;
  "container rm") rm -f "${CONTAINERS_DIR}/$4" ;;
  "container inspect") [ -e "${CONTAINERS_DIR}/$3" ] ;;
  *) exit 1 ;;
esac
DOCKER
  chmod +x "${work}/bin/df" "${work}/bin/docker"
  PATH="${work}/bin:${PATH}"
  export DOCKER_LOG="${work}/docker.log"
  export CONTAINERS_DIR="${work}/containers" work
  mkdir "${CONTAINERS_DIR}" "${work}/tmp"
  export TMPDIR="${work}/tmp"
  : >"${DOCKER_LOG}"
  export HOST_FREE_KB=$((100 * GB_KB))
  export DOCKER_FREE_KB=$((100 * GB_KB))
  unset SOLIBRE_DISK_FLOOR_GB
}

teardown() {
  rm -rf "${work}"
}

# Prints the lines the stand-in docker logged that start a container.
containers_started() {
  grep '^run ' "${DOCKER_LOG}" || true
}

@test "plenty of space on both disks passes quietly" {
  run --separate-stderr sh "${script}" some-image
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ -z "${stderr}" ]]
}

@test "a host disk under the floor gets the Refusal, rounded down, and starts no container" {
  HOST_FREE_KB=$((60 * GB_KB - 1))
  run --separate-stderr sh "${script}" some-image
  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == "disk floor: 59 GB free on the host disk, under the floor of 60 GB; free some with make prune-checkouts or make trim-store, or set SOLIBRE_DISK_FLOOR_GB" ]]
  [[ -z "$(containers_started)" ]]
}

@test "a Docker disk under the floor gets the Refusal naming Docker's disk" {
  DOCKER_FREE_KB=$((12 * GB_KB))
  run --separate-stderr sh "${script}" some-image
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == "disk floor: 12 GB free on Docker's disk, under the floor of 60 GB; free some with make prune-checkouts or make trim-store, or set SOLIBRE_DISK_FLOOR_GB" ]]
}

@test "a Docker disk is measured in a container of the image, offline, that is removed with it" {
  run sh "${script}" some-image
  [[ "${status}" -eq 0 ]]
  [[ "$(containers_started)" == run\ --rm\ --network\ none\ --name\ myfoss-os-disk-floor-p*\ some-image\ df\ -Pk\ / ]]
}

@test "the image missing leaves Docker's disk unmeasured" {
  IMAGE_MISSING=1
  DOCKER_FREE_KB=1
  export IMAGE_MISSING DOCKER_FREE_KB
  run sh "${script}" some-image
  [[ "${status}" -eq 0 ]]
  [[ -z "$(containers_started)" ]]
}

@test "with no image Docker's disk is not measured" {
  DOCKER_FREE_KB=1
  run sh "${script}"
  [[ "${status}" -eq 0 ]]
  [[ ! -s "${DOCKER_LOG}" ]]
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
  run sh "${script}" some-image
  [[ "${status}" -eq 0 ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

@test "any other value of the floor is refused with status 2, starting no container" {
  local value
  for value in abc '' -1 1.5 '60 GB' 0x10 ' 5'; do
    export SOLIBRE_DISK_FLOOR_GB="${value}"
    run --separate-stderr sh "${script}" some-image
    [[ "${status}" -eq 2 ]]
    [[ -z "${output}" ]]
    [[ "${stderr}" == "disk floor: SOLIBRE_DISK_FLOOR_GB must be a whole number of GB, not '${value}'" ]]
  done
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Prints what the run left: containers and files under TMPDIR.
leftovers() {
  ls -A "${CONTAINERS_DIR}"
  ls -A "${TMPDIR}"
}

# Covers: shared-store R4, R5
@test "a run that passes leaves no container and no file" {
  run sh "${script}" some-image
  [[ "${status}" -eq 0 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5
@test "a run that fails, by the Refusal or by Docker, leaves no container and no file" {
  HOST_FREE_KB=1
  run sh "${script}" some-image
  [[ "${status}" -eq 1 ]]
  [[ -z "$(leftovers)" ]]
  HOST_FREE_KB=$((100 * GB_KB))
  DOCKER_RUN_FAILS=1
  export DOCKER_RUN_FAILS
  run sh "${script}" some-image
  [[ "${status}" -eq 1 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5, R6
@test "INT and TERM, once the container has started, remove it and end with 130 and 143" {
  local signal expected
  export DOCKER_RUN_HANGS=1
  for signal in INT:130 TERM:143; do
    expected="${signal#*:}"
    rm -f "${work}/docker.pid"
    # A background job ignores INT, which a script can't then trap, so the
    # launcher restores it before it starts the script.
    python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' sh "${script}" some-image &
    pid=$!
    while [[ ! -s "${work}/docker.pid" ]]; do sleep 0.1; done
    kill -"${signal%:*}" "${pid}" "$(cat "${work}/docker.pid")"
    status=0
    wait "${pid}" || status=$?
    [[ "${status}" -eq "${expected}" ]]
    [[ -z "$(leftovers)" ]]
  done
}
