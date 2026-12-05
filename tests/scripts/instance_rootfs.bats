# Covers: two-instances R38
#
# Publishing the amd64 image's root file system into the store (flow 9): unless
# the store has it, the image builder's tar is streamed into the Store's stage
# in the shared instance, and committed only when both ends of the pipe
# succeeded, abandoned otherwise, with the fake docker.
#
# The variables the support file's setup makes are read here, and the scripts
# the tests give Instance are single-quoted, to be expanded by its shell.
# shellcheck disable=SC2154,SC2016

bats_require_minimum_version 1.5.0

load instance_support

setup() {
  instance_setup
  sandbox=/usr/local/libexec/solibre/step-sandbox
  have_shared
  mkdir -p "${checkout}/tools"
  printf 'x\n' >"${checkout}/tools/t.py"
  git -C "${checkout}" add tools
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -m tools
  h=0123456789ab
}

# Prints the logged Store commands of the shared instance, one a line, as the
# words after the Store's --store option.
store_calls() {
  logged "exec .*${SHARED_CONTAINER} ${sandbox} drop " \
    | sed -n 's/.* -m tools.store --store \/store //p'
}

# Covers: two-instances R38
@test "a root file system the store has is not built or staged" {
  run_inst "instance::publish_rootfs ${h}"

  [[ "${status}" -eq 0 ]]
  [[ "$(store_calls)" == "rootfs has ${h}" ]]
  [[ -z "$(logged 'build-image --amd64-rootfs')" ]]
}

# Covers: two-instances R38
@test "a missing one is built by the image builder, streamed into a stage and committed" {
  FAKE_EXIT_ON='has=1' run_inst "instance::publish_rootfs ${h}"

  [[ "${status}" -eq 0 ]]
  [[ "$(store_calls)" == "rootfs has ${h}"$'\n'"rootfs stage ${h}"$'\n'"rootfs commit ${h}" ]]
  [[ -n "$(logged 'build-image --amd64-rootfs')" ]]
  [[ -n "$(logged "exec -i ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ --store-writer -- sh -c .* rootfs stage ${h}$")" ]]
  grep -lx ROOTFS "${fake}"/stdin.*
}

# Covers: two-instances R38
@test "the stage is written under the machine's image hold, which is let go after" {
  FAKE_EXIT_ON='has=1' run_inst "instance::publish_rootfs ${h}"

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${fake}/image-holds-at-stage")" == *.exclusive ]]
  [[ -z "$(ls "${XDG_STATE_HOME}/${NAME_PREFIX}/image")" ]]
}

# Covers: two-instances R38
@test "a build that ends short is abandoned, never committed, and the call fails" {
  FAKE_EXIT_ON='has=1' FAKE_ROOTFS_BUILD_FAILS=1 run_inst "instance::publish_rootfs ${h}"

  [[ "${status}" -eq 1 ]]
  [[ "$(store_calls)" == "rootfs has ${h}"$'\n'"rootfs stage ${h}"$'\n'"rootfs abandon ${h}" ]]
}

# Covers: two-instances R38
@test "a stage that fails is abandoned, never committed, and the call fails" {
  FAKE_EXIT_ON='has=1 stage=1' run_inst "instance::publish_rootfs ${h}"

  [[ "${status}" -eq 1 ]]
  [[ "$(store_calls)" == "rootfs has ${h}"$'\n'"rootfs stage ${h}"$'\n'"rootfs abandon ${h}" ]]
}

# Covers: two-instances R38
@test "an answer of has that is neither yes nor no fails the call before it builds anything" {
  FAKE_EXIT_ON='has=3' run_inst "instance::publish_rootfs ${h}"

  [[ "${status}" -eq 1 ]]
  [[ "$(store_calls)" == "rootfs has ${h}" ]]
  [[ -z "$(logged 'build-image --amd64-rootfs')" ]]
}

# Covers: two-instances R38
@test "the command line's publish-rootfs is the function" {
  run --separate-stderr bash -c "cd '${checkout}' && '${scripts}/instance' publish-rootfs ${h}"

  [[ "${status}" -eq 0 ]]
  [[ "$(store_calls)" == "rootfs has ${h}" ]]
}
