# Covers: two-instances R6, R38
#
# Image collection (flow 1, last part): after a build, under the image hold,
# each dev image no container uses is removed, with its amd64 image and its
# root file system in the store, and a removal that fails says so and changes
# no status, with the fake docker.
#
# The variables the support file's setup makes are read here, and the scripts
# the tests give Instance are single-quoted, to be expanded by its shell.
# shellcheck disable=SC2154,SC2016

bats_require_minimum_version 1.5.0

load instance_support

setup() {
  instance_setup
  name="$(instance_context "${checkout}" | sed -n 2p)"
  container="$(instance_container "${name}")"
  sandbox=/usr/local/libexec/solibre/step-sandbox
  # The shared container runs the master image, which the tree has no use for.
  have_shared "${FAKE_MASTER_TAG}"
  stale_c="${NAME_PREFIX}-dev:cccccccccccc"
  stale_d="${NAME_PREFIX}-dev:dddddddddddd"
  have_image "${stale_c}"
  have_image "${stale_d}"
  mkdir -p "${fake}/i/${NAME_PREFIX}-dev-amd64:cccccccccccc"
  mkdir -p "${checkout}/tools"
  printf 'x\n' >"${checkout}/tools/t.py"
  git -C "${checkout}" add tools
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -m tools
}

# Prints the tags of the images the fake has, sorted.
images() {
  for folder in "${fake}"/i/*; do
    [[ -d "${folder}" ]] && printf '%s\n' "${folder##*/}"
  done | sort
}

# Covers: two-instances R6
@test "after a build each dev image no container uses is removed, with its amd64 image" {
  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(images)" == "${FAKE_TAG}"$'\n'"${FAKE_MASTER_TAG}" ]]
  [[ -n "$(logged "image rm ${stale_c}$")" ]]
  [[ -n "$(logged "image rm ${stale_d}$")" ]]
  [[ -n "$(logged "image rm ${NAME_PREFIX}-dev-amd64:cccccccccccc$")" ]]
}

# Covers: two-instances R6
@test "an image a stopped container uses is kept" {
  have_container "${NAME_PREFIX}-stopped" false "${stale_c}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "image rm ${stale_c}$")" ]]
  [[ -n "$(logged "image rm ${stale_d}$")" ]]
}

# Covers: two-instances R38
@test "each removed image's root file system is dropped from the store in the shared instance" {
  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ --store-writer -- sh -c .* -m tools.store --store /store rootfs drop cccccccccccc$")" ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ --store-writer -- sh -c .* -m tools.store --store /store rootfs drop dddddddddddd$")" ]]
}

# Covers: two-instances R6
@test "nothing is collected when no image was built" {
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "image rm ")" ]]
}

# Covers: two-instances R6
@test "a removal that fails prints the cleanup line, goes on and changes no status" {
  FAKE_IMAGE_RM_FAILS="${stale_c}" run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" == *"cleanup: could not remove ${stale_c}"* ]]
  [[ -n "$(logged "image rm ${stale_d}$")" ]]
}

# Covers: two-instances R38
@test "a root file system that can't be dropped prints the cleanup line and changes no status" {
  FAKE_EXEC_FAILS='rootfs' run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" == *"cleanup: could not remove amd64/cccccccccccc/"* ]]
}

# Covers: audit-fixes R8
@test "an amd64 image with no dev image left is removed, and its root file system dropped" {
  mkdir -p "${fake}/i/${NAME_PREFIX}-dev-amd64:eeeeeeeeeeee"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" != *cleanup* ]]
  [[ -n "$(logged "image rm ${NAME_PREFIX}-dev-amd64:eeeeeeeeeeee$")" ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ --store-writer -- sh -c .* -m tools.store --store /store rootfs drop eeeeeeeeeeee$")" ]]
}

# Covers: audit-fixes R8
@test "the amd64 image of a dev image a container uses is kept, with its root file system" {
  mkdir -p "${fake}/i/${NAME_PREFIX}-dev-amd64:ffffffffffff"
  have_image "${NAME_PREFIX}-dev:ffffffffffff"
  have_container "${NAME_PREFIX}-stopped" false "${NAME_PREFIX}-dev:ffffffffffff"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "image rm ${NAME_PREFIX}-dev-amd64:ffffffffffff$")" ]]
  [[ -z "$(logged "exec .* rootfs drop ffffffffffff$")" ]]
  [[ -n "$(logged "exec .* rootfs drop cccccccccccc$")" ]]
  [[ -z "$(logged "image rm ${NAME_PREFIX}-dev:ffffffffffff$")" ]]
}

# Covers: audit-fixes R8
@test "an amd64 image that can't be removed prints the cleanup line and changes no status" {
  mkdir -p "${fake}/i/${NAME_PREFIX}-dev-amd64:eeeeeeeeeeee"

  FAKE_IMAGE_RM_FAILS="${NAME_PREFIX}-dev-amd64:eeeeeeeeeeee" run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" == *"cleanup: could not remove ${NAME_PREFIX}-dev-amd64:eeeeeeeeeeee"* ]]
}
