# Covers: shared-store R4, R5, R30
#
# scripts/tree-volume.sh against a stand-in `docker` that keeps volumes and
# containers as files, prints a Mountpoint for each volume, and logs every
# call: the work volume made when it is missing, the run volume's folders,
# the overlay's options from the two Mountpoints, Docker's message when a
# step fails, and nothing left by its own container.

# Each case exports its variables for the script and the stand-in.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  script="${BATS_TEST_DIRNAME}/../../scripts/tree-volume.sh"
  mkdir -p "${work}/bin" "${work}/volumes" "${work}/containers" "${work}/tmp"
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
printf '%s\n' "$*" >>"${DOCKER_LOG}"
case "$1 $2" in
  "volume inspect")
    # docker volume inspect [-f <format>] <name>
    for arg; do name=${arg}; done
    [ -e "${VOLUMES_DIR}/${name}" ] || exit 1
    case "$3" in
      -f | --format) printf '/var/lib/docker/volumes/%s/_data\n' "${name}" ;;
      *) ;;
    esac ;;
  "volume create")
    for arg; do name=${arg}; done
    if [ "${name}" = "${CREATE_FAILS:-}" ]; then
      printf 'Error response from daemon: cannot create %s\n' "${name}" >&2
      exit 1
    fi
    : >"${VOLUMES_DIR}/${name}"
    printf '%s\n' "${name}" ;;
  "run --rm")
    for arg; do name=${arg}; [ "${prev:-}" != --name ] || break; prev=${arg}; done
    : >"${CONTAINERS_DIR}/${name}"
    if [ -n "${DOCKER_RUN_HANGS:-}" ]; then
      printf '%s' "$$" >"${STAND_IN_DIR}/docker.pid"
      sleep 30 >/dev/null 2>&1 &
      trap 'kill $!; rm -f "${CONTAINERS_DIR}/${name}"; exit 143' TERM INT
      wait $!
    fi
    if [ -n "${DOCKER_RUN_FAILS:-}" ]; then
      printf 'docker: container failed\n' >&2
      rm -f "${CONTAINERS_DIR}/${name}"
      exit 1
    fi
    rm -f "${CONTAINERS_DIR}/${name}" ;;
  "container ls") ls "${CONTAINERS_DIR}" ;;
  "container rm") rm -f "${CONTAINERS_DIR}/$4" ;;
  "container inspect") [ -e "${CONTAINERS_DIR}/$3" ] ;;
  *) exit 1 ;;
esac
DOCKER
  chmod +x "${work}/bin/docker"
  PATH="${work}/bin:${PATH}"
  export DOCKER_LOG="${work}/docker.log"
  export VOLUMES_DIR="${work}/volumes" CONTAINERS_DIR="${work}/containers"
  export STAND_IN_DIR="${work}"
  export TMPDIR="${work}/tmp"
  : >"${DOCKER_LOG}"
  : >"${VOLUMES_DIR}/work-vol"
  unset DOCKER_RUN_HANGS DOCKER_RUN_FAILS CREATE_FAILS
}

teardown() {
  rm -rf "${work}"
}

# Prints what the run left behind: containers and files under TMPDIR.
leftovers() {
  ls -A "${CONTAINERS_DIR}"
  ls -A "${TMPDIR}"
}

@test "the tree volume is an overlay over the work volume with the run volume's folders" {
  run sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 0 ]]
  [[ -e "${VOLUMES_DIR}/run-vol" && -e "${VOLUMES_DIR}/tree-vol" ]]
  local lower=/var/lib/docker/volumes/work-vol/_data
  local upper=/var/lib/docker/volumes/run-vol/_data
  grep -qxF -- "volume create --driver local --opt type=overlay --opt device=overlay --opt o=lowerdir=${lower},upperdir=${upper}/upper,workdir=${upper}/work tree-vol" "${DOCKER_LOG}"
}

@test "the run volume gets its upper and work folders from one offline container of the image" {
  run sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c '^run ' "${DOCKER_LOG}")" -eq 1 ]]
  grep -q '^run --rm --network none --name myfoss-os-tree-volume-folders-p[0-9]*.* -v run-vol:/run some-image mkdir /run/upper /run/work$' "${DOCKER_LOG}"
}

@test "the run volume is made before its folders, and the tree volume last" {
  run sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 0 ]]
  local made_run folders made_tree
  made_run="$(grep -n '^volume create .* run-vol$' "${DOCKER_LOG}" | cut -d: -f1)"
  folders="$(grep -n '^run ' "${DOCKER_LOG}" | cut -d: -f1)"
  made_tree="$(grep -n '^volume create .* tree-vol$' "${DOCKER_LOG}" | cut -d: -f1)"
  [[ "${made_run}" -lt "${folders}" && "${folders}" -lt "${made_tree}" ]]
}

@test "a work volume that is missing is made" {
  rm "${VOLUMES_DIR}/work-vol"
  run sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 0 ]]
  [[ -e "${VOLUMES_DIR}/work-vol" ]]
  grep -qx 'volume create work-vol' "${DOCKER_LOG}"
}

@test "a work volume that is there is not made again" {
  run sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 0 ]]
  run ! grep -qx 'volume create work-vol' "${DOCKER_LOG}"
}

@test "Docker's message is passed on when a step fails, with status 1" {
  CREATE_FAILS=tree-vol
  export CREATE_FAILS
  run --separate-stderr sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *'Error response from daemon: cannot create tree-vol'* ]]
  unset CREATE_FAILS
  DOCKER_RUN_FAILS=1
  export DOCKER_RUN_FAILS
  run --separate-stderr sh "${script}" some-image work-vol run-vol2 tree-vol2
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *'docker: container failed'* ]]
  run ! grep -q 'tree-vol2$' "${DOCKER_LOG}"
}

@test "the wrong number of arguments gets the usage line, status 2, and starts nothing" {
  run --separate-stderr sh "${script}" some-image work-vol
  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == 'usage: tree-volume.sh <image> <work volume> <run volume> <tree volume>' ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: shared-store R4, R5
@test "a run that passes leaves no container and no file" {
  run sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 0 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5
@test "a run that fails leaves no container and no file" {
  CREATE_FAILS=tree-vol
  export CREATE_FAILS
  run sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 1 ]]
  [[ -z "$(leftovers)" ]]
  unset CREATE_FAILS
  DOCKER_RUN_FAILS=1
  export DOCKER_RUN_FAILS
  run sh "${script}" some-image work-vol run-vol tree-vol
  [[ "${status}" -eq 1 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5, R6
@test "INT and TERM, once its container has started, remove it and end with 130 and 143" {
  local signal expected
  export DOCKER_RUN_HANGS=1
  for signal in INT:130 TERM:143; do
    expected="${signal#*:}"
    rm -f "${work}/docker.pid"
    # A background job ignores INT, which a script can't then trap, so the
    # launcher restores it before it starts the script.
    python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' sh "${script}" some-image work-vol run-vol tree-vol &
    pid=$!
    for _ in $(seq 100); do
      [[ -s "${work}/docker.pid" ]] && break
      sleep 0.1
    done
    [[ -s "${work}/docker.pid" ]]
    kill -"${signal%:*}" "${pid}" "$(cat "${work}/docker.pid")"
    status=0
    wait "${pid}" || status=$?
    [[ "${status}" -eq "${expected}" ]]
    [[ -z "$(leftovers)" ]]
  done
}
