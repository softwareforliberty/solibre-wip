# Covers: shared-store R1, R3, R4
#
# The Makefile's host half in a fake checkout: the disk floor before every
# target that starts a container and never before the targets that free
# space, and each container started from a shell that cleans up. Dry runs
# read the recipes; the real runs use a stand-in floor that refuses, and a
# stand-in docker that logs its calls.

# shellcheck disable=SC2016 # The stand-ins' text is for their own shell.

setup() {
  repo="${PWD}"
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/main/scripts" "${work}/main/.git" \
    "${work}/main/vendor/kernel/org.a"
  cp "${repo}/Makefile" "${work}/main/"
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/cleanup.sh" \
    "${repo}/scripts/vendor-volumes.sh" "${work}/main/scripts/"
  printf 'VERSION=1\n' >"${work}/main/vendor/kernel/org.a/get.sh"
  printf '#!/bin/sh\necho "$0 $*" >>"${FLOOR_LOG}"\nexit 1\n' \
    >"${work}/main/scripts/disk-floor.sh"
  printf '#!/bin/sh\necho "$*" >>"${DOCKER_LOG}"\n' >"${work}/bin/docker"
  printf '#!/bin/sh\nexit 1\n' >"${work}/bin/pkill"
  chmod +x "${work}/bin/docker" "${work}/bin/pkill"
  export FLOOR_LOG="${work}/floor.log" DOCKER_LOG="${work}/docker.log"
  : >"${FLOOR_LOG}"
  : >"${DOCKER_LOG}"
  PATH="${work}/bin:${PATH}"
  cd "${work}/main" || return
}

teardown() {
  rm -rf "${work}"
}

@test "the image targets run the floor with the image, then the image builder" {
  local target
  for target in docker-image docker-build; do
    run make -n "${target}"
    [[ "${status}" -eq 0 ]]
    [[ "${lines[0]}" == "sh scripts/disk-floor.sh myfoss-os-dev" ]]
    [[ "${lines[1]}" == "sh scripts/build-image.sh myfoss-os-dev"* ]]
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

@test "every container a recipe starts is started by a shell that cleans up" {
  local target
  for target in build shell docs; do
    run make -n "${target}"
    [[ "${status}" -eq 0 ]]
    grep -q "^\. scripts/cleanup.sh && cleanup_init '' && docker run " \
      <<<"${output}"
    [[ "$(grep -c 'docker run ' <<<"${output}")" -eq "$(grep -c "cleanup_init '' && docker run " <<<"${output}")" ]]
  done
}

@test "a linked worktree's cleanup is given its suffix" {
  rm -rf "${work}/main/.git"
  printf 'gitdir: elsewhere\n' >"${work}/main/.git"
  local suffix
  suffix="$(sh scripts/checkout-suffix.sh)"
  run make -n shell
  [[ "${output}" == *"cleanup_init '${suffix}' && docker run "* ]]
}
