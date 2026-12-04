# Covers: two-instances R1, R3, R4, R6, R15, R17
#
# Ensuring the shared instance (flow 2): which image it runs, what it creates
# and replaces, R1's exception while master predates the task, and what it does
# when master's image does not build, with the fake docker.
#
# The variables the support file's setup makes are read here, and the scripts
# the tests give Instance are single-quoted, to be expanded by its shell.
# shellcheck disable=SC2154,SC2016

bats_require_minimum_version 1.5.0

load instance_support

setup() {
  instance_setup
}

# Makes a master branch whose head has docker/instance/'s two files, or not.
# Arguments:
#   with or without.
make_master() {
  git -C "${checkout}" branch master
  [[ "$1" == with ]] || return 0
  git -C "${checkout}" switch -q master
  mkdir -p "${checkout}/docker/instance"
  printf 'SYS_ADMIN\n' >"${checkout}/docker/instance/capabilities"
  printf '{}\n' >"${checkout}/docker/instance/seccomp.json"
  git -C "${checkout}" add docker
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -m labels
  git -C "${checkout}" switch -q main
}

# Prints the lines the fake logged that built an image.
builds() {
  logged 'build-image'
}

# Covers: two-instances R1, R3, R17
@test "a missing shared instance is made: the store volume, then the container, offline of nothing, with the store its only mount, and set up" {
  make_master with

  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ -d "${fake}/v/${STORE_VOLUME}" ]]
  create="$(cat "${fake}/c/${SHARED_CONTAINER}/create")"
  [[ "${create}" == "--init --name ${SHARED_CONTAINER} "* ]]
  [[ "${create}" == *"--cap-add SYS_ADMIN --cap-add NET_ADMIN "* ]]
  [[ "${create}" == *"--security-opt no-new-privileges "* ]]
  [[ "${create}" != *"--network"* ]]
  [[ "${create}" == *"-v ${STORE_VOLUME}:/store ${FAKE_MASTER_TAG} sleep infinity" ]]
  [[ "${create}" != *"/checkout"* && "${create}" != *"/work"* ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/run")" == true ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} /usr/local/libexec/solibre/step-sandbox init --shared")" ]]
}

# Covers: two-instances R1, R6
@test "it runs the image of master's head, built from master's files" {
  make_master with

  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/image")" == "${FAKE_MASTER_TAG}" ]]
  [[ "$(builds)" == 'build-image --master --quiet' ]]
}

# Covers: two-instances R1
@test "when master predates the sandbox's labels, its image is not built: the tree's is used, with R1's line once" {
  make_master without

  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" == "shared instance: master's image predates instances; using ${FAKE_TAG}" ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/image")" == "${FAKE_TAG}" ]]
  [[ "$(builds)" == 'build-image --quiet' ]]
}

# Covers: two-instances R1
@test "with no master it runs the tree's image, and a container that exists is never replaced" {
  have_shared "${NAME_PREFIX}-dev:cccccccccccc"

  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ -z "${stderr}" ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/image")" == "${NAME_PREFIX}-dev:cccccccccccc" ]]
  [[ -z "$(logged 'container rm')" ]]
}

# Covers: two-instances R1
@test "with no master and no container, the tree's image makes it" {
  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/image")" == "${FAKE_TAG}" ]]
}

# Covers: two-instances R1
@test "when master's image does not build, a running shared container is kept, with R1's line once" {
  make_master with
  have_shared "${NAME_PREFIX}-dev:cccccccccccc"

  FAKE_MASTER_BUILD_FAILS=1 run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" == *"shared instance: master's image does not build; keeping ${NAME_PREFIX}-dev:cccccccccccc" ]]
  [[ "$(grep -c "master's image does not build" <<<"${stderr}")" -eq 1 ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/image")" == "${NAME_PREFIX}-dev:cccccccccccc" ]]
  [[ -z "$(logged 'container rm')" ]]
}

# Covers: two-instances R1
@test "when master's image does not build and there is no shared container, the run fails" {
  make_master with

  FAKE_MASTER_BUILD_FAILS=1 run_inst 'instance::open shared'

  [[ "${status}" -ne 0 ]]
  [[ ! -d "${fake}/c/${SHARED_CONTAINER}" ]]
}

# Covers: two-instances R4
@test "a shared container of another image than master's is replaced, with its volume kept" {
  make_master with
  have_shared "${NAME_PREFIX}-dev:cccccccccccc"

  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/image")" == "${FAKE_MASTER_TAG}" ]]
  [[ -n "$(logged "container rm -f ${SHARED_CONTAINER}")" ]]
  [[ -z "$(logged 'volume (create|rm) ')" ]]
}

# Covers: two-instances R1, R15
@test "under R1's exception a gate copy's or child worktree's own image replaces the shared container's" {
  make_master without
  have_shared

  FAKE_TAG="${NAME_PREFIX}-dev:dddddddddddd" run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/image")" == "${NAME_PREFIX}-dev:dddddddddddd" ]]
}

# Covers: two-instances R3
@test "a stopped shared container is started again" {
  make_master with
  have_image "${FAKE_MASTER_TAG}"
  have_container "${SHARED_CONTAINER}" false "${FAKE_MASTER_TAG}"
  have_volume "${STORE_VOLUME}"

  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/run")" == true ]]
  [[ -n "$(logged "start ${SHARED_CONTAINER}")" ]]
  [[ -z "$(logged 'create ')" ]]
}

# Covers: two-instances R3
@test "it makes no checkout instance and takes no seed" {
  make_master with

  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ "$(logged 'volume create ')" == "volume create ${STORE_VOLUME}" ]]
  [[ "$(logged 'create ' | wc -l)" -eq 1 ]]
}

# Covers: two-instances R3
@test "a checkout instance made first makes the shared one, and lets go of it when it is made" {
  make_master with

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -d "${fake}/c/${SHARED_CONTAINER}" ]]
  [[ "$(logged 'create ' | wc -l)" -eq 2 ]]
  [[ -z "$(ls "${work}/state/${NAME_PREFIX}/shared")" ]]
}

# Covers: two-instances R1
@test "the shared hold is the machine's, taken shared, and dropped when the run ends" {
  make_master with

  run_inst 'instance::open shared
    ls "${XDG_STATE_HOME}/${NAME_PREFIX}/shared"'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *.shared ]]
  [[ -z "$(ls "${work}/state/${NAME_PREFIX}/shared")" ]]
}

# State's hold order: the checkout's before the machine's.
@test "opening a run or command after the shared instance fails, and the other way round it adds the hold" {
  make_master with

  run_inst 'instance::open shared && instance::open command'
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"cannot take the container hold while holding shared"* ]]

  run_inst 'instance::open command && instance::open shared && echo both'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == both ]]
}
