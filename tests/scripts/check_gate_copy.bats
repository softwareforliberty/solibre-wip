# Covers: gate-copy

# The gate runs in a throwaway copy of what's staged, a linked worktree that
# vibes makes, with VIBES_GATE_CHECKOUT naming the checkout. The copy builds
# with the checkout's image, volumes and gate test folder, which are warm,
# and starts containers of its own, which scripts/check-cleanup removes; its
# files take the checkout's times where they're the same there, so make
# rebuilds only what differs. Each test works in a scratch repository and
# its linked worktree.

bats_require_minimum_version 1.5.0

setup() {
  repo="${PWD}"
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  checkout="${BATS_TEST_TMPDIR}/main"
  git init -q "${checkout}"
  mkdir "${checkout}/scripts"
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/checkout-id.sh" \
    "${repo}/scripts/gate-folder.sh" "${checkout}/scripts/"
  printf 'int a;\n' >"${checkout}/a.c"
  printf 'int b;\n' >"${checkout}/b.c"
  git -C "${checkout}" add .
  git -C "${checkout}" -c user.name=t -c user.email=t@t.invalid \
    -c commit.gpgsign=false commit -q -m files
  copy="${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  git -C "${checkout}" worktree add -q --detach "${copy}"
  own="$(sh scripts/checkout-suffix.sh "${copy}")"
}

@test "in the gate's copy, the image and volumes are the checkout's, the containers the copy's" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  [[ "${IMAGE}" == myfoss-os-dev ]]
  [[ "${OBJ_VOLUME}" == myfoss-os-build-obj ]]
  [[ -z "${CHECKOUT_SUFFIX}" ]]
  [[ "${GATE_CONTAINER}" == "myfoss-os-gate${own}" ]]
  [[ "$(run_name)" == "myfoss-os-check-p$$${own}" ]]
}

@test "outside the gate's copy, every name has the checkout's own suffix" {
  cd "${copy}"
  set_names
  [[ "${IMAGE}" == "myfoss-os-dev${own}" ]]
  [[ "${OBJ_VOLUME}" == "myfoss-os-build-obj${own}" ]]
  [[ "${GATE_CONTAINER}" == "myfoss-os-gate${own}" ]]
  [[ "$(run_name)" == "myfoss-os-check-p$$${own}" ]]
}

@test "the gate's copy of a main checkout builds its tests in the checkout's folder" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  [[ "$(gate_test_folder)" == "build/obj/tests/gate-$(cd "${checkout}" && sh scripts/checkout-id.sh)" ]]
}

@test "the copy's files take the checkout's times, but not those changed there since" {
  printf 'int b2;\n' >"${checkout}/b.c"
  touch -t 202001010000 "${checkout}/a.c" "${checkout}/b.c"
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" take_checkout_times
  [[ ! a.c -nt "${checkout}/a.c" && ! a.c -ot "${checkout}/a.c" ]]
  [[ b.c -nt "${checkout}/b.c" ]]
}

# Stages the content given for a.c in the checkout and the copy, as when a
# commit's file was edited while an earlier commit's gate built the old one.
stage_a() {
  printf '%s\n' "$1" >"${checkout}/a.c"
  git -C "${checkout}" add a.c
  printf '%s\n' "$1" >"${copy}/a.c"
  git -C "${copy}" add a.c
  touch -t 202001010000 "${checkout}/a.c"
}

@test "a file whose content changed since the last copy's run keeps the copy's time, so it is rebuilt" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" take_checkout_times

  stage_a 'int a2;'
  VIBES_GATE_CHECKOUT="${checkout}" take_checkout_times
  [[ a.c -nt "${checkout}/a.c" ]]

  stage_a 'int a2;'
  touch b.c
  VIBES_GATE_CHECKOUT="${checkout}" take_checkout_times
  [[ ! a.c -nt "${checkout}/a.c" && ! a.c -ot "${checkout}/a.c" ]]
}

@test "outside the gate's copy, no file's time changes" {
  touch -t 202001010000 "${checkout}/a.c"
  cd "${copy}"
  take_checkout_times
  [[ a.c -nt "${checkout}/a.c" ]]
}

# Covers: shared-store R30
@test "in the gate's copy, the run volume and the tree volume are named for the copy's run" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  [[ "${RUN_VOLUME}" == "myfoss-os-run-check-p$$${own}" ]]
  [[ "${TREE_VOLUME}" == "myfoss-os-tree-check-p$$${own}" ]]
}

# Covers: shared-store R32
@test "outside the gate's copy, there is no run volume and no tree volume" {
  cd "${copy}"
  set_names
  [[ -z "${RUN_VOLUME}" ]]
  [[ -z "${TREE_VOLUME}" ]]
}

# Stands in for the Docker calls of the tree volume: tree_volume logs its
# arguments, and the stand-in docker prints each command line.
use_stand_ins() {
  mkdir -p "${BATS_TEST_TMPDIR}/bin"
  printf '#!/bin/sh\nprintf "%%s\\n" "$*"\n' >"${BATS_TEST_TMPDIR}/bin/docker"
  chmod +x "${BATS_TEST_TMPDIR}/bin/docker"
  PATH="${BATS_TEST_TMPDIR}/bin:${PATH}"
  # shellcheck disable=SC2329 # The gate's functions call them.
  image_ready() { :; }
  # shellcheck disable=SC2329 # make_tree_volume calls it.
  tree_volume() { printf '%s\n' "$*" >>"${BATS_TEST_TMPDIR}/tree-volume.log"; }
  vendor_mounts() { :; }
  vendor_ready() { :; }
}

# Covers: shared-store R30
@test "in the gate's copy, a build container mounts the tree volume where the work volume was" {
  use_stand_ins
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  run dev_obj true
  [[ "${output}" == *" -v ${TREE_VOLUME}:/os/build/obj "* ]]
  [[ "${output}" != *" -v ${OBJ_VOLUME}:/os/build/obj "* ]]
}

# Covers: shared-store R32
@test "outside the gate's copy, a build container mounts the checkout's own work volume" {
  use_stand_ins
  cd "${copy}"
  set_names
  run dev_obj true
  [[ "${output}" == *" -v ${OBJ_VOLUME}:/os/build/obj "* ]]
}

# Covers: shared-store R30
@test "the gate's copy makes its tree volume over the checkout's work volume, registering both for removal" {
  use_stand_ins
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  make_tree_volume
  [[ "$(cat "${BATS_TEST_TMPDIR}/tree-volume.log")" == "${IMAGE} ${OBJ_VOLUME} ${RUN_VOLUME} ${TREE_VOLUME}" ]]
  # The last registered is removed first, so the tree volume goes before the
  # run volume it lies over.
  [[ "${_CLEANUP_VOLUMES}" == "${TREE_VOLUME}"$'\n'"${RUN_VOLUME}"$'\n' ]]
}

# Covers: shared-store R32
@test "outside the gate's copy, no tree volume is made and nothing is registered" {
  use_stand_ins
  cd "${copy}"
  set_names
  make_tree_volume
  [[ ! -e "${BATS_TEST_TMPDIR}/tree-volume.log" ]]
  [[ -z "${_CLEANUP_VOLUMES-}" ]]
}

# Covers: shared-store R30
@test "a tree volume that cannot be made fails the run with Docker's message" {
  use_stand_ins
  tree_volume() {
    printf 'Error response from daemon: no overlay\n' >&2
    return 1
  }
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  run --separate-stderr make_tree_volume
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == "could not make the copy's tree volume: Error response from daemon: no overlay" ]]
}
