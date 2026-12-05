# Covers: shared-store R1, R3, R4; two-instances R37
#
# The Makefile's host half in a fake checkout: the disk floor, as
# scripts/disk-floor.sh measures it (the host's disk, then a running
# instance's), before every target that runs a step and never before the
# targets that free space. Dry runs read the recipes; the real runs use a
# stand-in floor that refuses, a stand-in instance that logs its steps and a
# stand-in docker that logs its calls.

# shellcheck disable=SC2016 # The stand-ins' text is for their own shell.

setup() {
  repo="${PWD}"
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/main/scripts" "${work}/main/.git" \
    "${work}/main/vendor/kernel/org.a"
  cp "${repo}/Makefile" "${work}/main/"
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/cleanup.sh" \
    "${repo}/scripts/vendor-folders.sh" "${work}/main/scripts/"
  printf 'VERSION=1\n' >"${work}/main/vendor/kernel/org.a/get.sh"
  printf '#!/bin/sh\necho "$0 $*" >>"${FLOOR_LOG}"\nexit 1\n' \
    >"${work}/main/scripts/disk-floor.sh"
  printf '#!/bin/sh\necho "$*" >>"${DOCKER_LOG}"\n' >"${work}/bin/docker"
  printf '#!/bin/sh\necho "$*" >>"${INSTANCE_LOG}"\n' \
    >"${work}/main/scripts/instance"
  printf '#!/bin/sh\nexit 1\n' >"${work}/bin/pkill"
  chmod +x "${work}/bin/docker" "${work}/bin/pkill" \
    "${work}/main/scripts/instance"
  export FLOOR_LOG="${work}/floor.log" DOCKER_LOG="${work}/docker.log"
  export INSTANCE_LOG="${work}/instance.log"
  : >"${FLOOR_LOG}"
  : >"${DOCKER_LOG}"
  : >"${INSTANCE_LOG}"
  PATH="${work}/bin:${PATH}"
  cd "${work}/main" || return
}

teardown() {
  rm -rf "${work}"
}

@test "the image targets run the floor, which measures the disks itself, then the image builder" {
  local target
  for target in docker-image docker-build; do
    run make -n "${target}"
    [[ "${status}" -eq 0 ]]
    [[ "${lines[0]}" == "sh scripts/disk-floor.sh" ]]
    [[ "${lines[1]}" == "sh scripts/build-image.sh"* ]]
  done
}

@test "a floor that refuses stops the image targets before Docker" {
  local target
  for target in docker-image docker-build; do
    run make "${target}"
    [[ "${status}" -ne 0 ]]
    [[ ! -s "${DOCKER_LOG}" ]]
  done
  [[ "$(wc -l <"${FLOOR_LOG}")" -eq 2 ]]
}

@test "the targets that free space never reach the floor, even when it refuses" {
  local target
  for target in clean distclean stop; do
    run make "${target}"
    [[ "${status}" -eq 0 ]]
  done
  run make -n prune-checkouts
  [[ "${status}" -eq 0 ]]
  [[ ! -s "${FLOOR_LOG}" ]]
  [[ "${output}" != *disk-floor* ]]
}

# Covers: two-instances R37
@test "a floor that refuses stops every target that runs a step before its first step" {
  local target
  for target in build shell docs update-references update-fuzz-seeds vendor; do
    run make "${target}"
    [[ "${status}" -ne 0 ]]
    [[ ! -s "${INSTANCE_LOG}" ]]
    [[ ! -s "${DOCKER_LOG}" ]]
  done
  [[ "$(wc -l <"${FLOOR_LOG}")" -eq 6 ]]
}

# Covers: two-instances R37
@test "the floor runs once, before the first step, in a target that runs several" {
  run make -n build
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c 'disk-floor.sh' <<<"${output}")" -eq 1 ]]
  [[ "$(grep -n 'disk-floor.sh' <<<"${output}" | cut -d: -f1)" -lt "$(grep -n 'scripts/instance step' <<<"${output}" | head -n1 | cut -d: -f1)" ]]
}

# Covers: two-instances R5
@test "every step a recipe runs is a step of Instance, which ends its own processes, and no recipe runs docker for one" {
  local target
  for target in build shell docs; do
    run make -n "${target}"
    [[ "${status}" -eq 0 ]]
    grep -q '^scripts/instance step make ' <<<"${output}"
    [[ "${output}" != *"docker run"* ]]
    [[ "${output}" != *cleanup_init* ]]
  done
}

# Covers: shared-store R3, R34
@test "trim-store never reaches the floor or the vendor fill, and asks the image builder only for the tag" {
  run make -n trim-store
  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *disk-floor* ]]
  [[ "${output}" != *fill-vendor* ]]
  [[ "${output}" != *docker-image* ]]
  [[ "${output}" == *'"$(sh scripts/build-image.sh --quiet)"'* ]]
  run make trim-store
  [[ ! -s "${FLOOR_LOG}" ]]
}

# Covers: shared-store R34
@test "trim-store runs one container that mounts the store and the checkout read-only, then prints its size" {
  run make -n trim-store
  [[ "$(grep -c 'docker run ' <<<"${output}")" -eq 1 ]]
  grep -q "^\. scripts/cleanup.sh && cleanup_init '' && docker run --rm --network none --name myfoss-os-make-trim-store-p" <<<"${output}"
  [[ "${output}" == *" -v myfoss-os-store:/store "* ]]
  [[ "${output}" == *':/os:ro"'* ]]
  [[ "${output}" != *build/obj* ]]
  [[ "${output}" != *volume-subpath* ]]
  [[ "${output}" == *"-m tools.store --store /store trim"* ]]
  [[ "${output}" == *"-m tools.store --store /store size"* ]]
}

# Covers: shared-store R33
@test "trim-store passes SOLIBRE_STORE_CAP_GB on when it is set, as a make variable or in the environment" {
  run make -n trim-store
  [[ "${output}" != *SOLIBRE_STORE_CAP_GB=* ]]
  run make -n trim-store SOLIBRE_STORE_CAP_GB=20
  [[ "${output}" == *"-e SOLIBRE_STORE_CAP_GB='20'"* ]]
  SOLIBRE_STORE_CAP_GB=30 run make -n trim-store
  [[ "${output}" == *"-e SOLIBRE_STORE_CAP_GB='30'"* ]]
}
