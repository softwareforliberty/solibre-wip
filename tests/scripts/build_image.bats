# Covers: shared-store R7
#
# The image builder against a stand-in `docker`, which keeps the id each tag
# names in a folder (STATE), gives a build the id NEW_ID, says how many tags
# the replaced image still has (OLD_TAGS) and which containers use it
# (USERS), and logs every call.

# Each case exports its variables for the stand-in.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  script="${BATS_TEST_DIRNAME}/../../scripts/build-image.sh"
  mkdir -p "${work}/bin" "${work}/state"
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
printf '%s\n' "$*" >>"${DOCKER_LOG}"
case "$1" in
  build)
    [ -z "${BUILD_FAILS:-}" ] || { echo 'docker: build failed' >&2; exit "${BUILD_FAILS}"; }
    while [ "$#" -gt 0 ]; do
      [ "$1" != --tag ] || tag=$2
      shift
    done
    printf '%s\n' "${NEW_ID}" >"${STATE}/${tag}"
    echo 'Successfully built' ;;
  image)
    case "$2 $3" in
      "inspect --format")
        case "$4" in
          '{{.Id}}') cat "${STATE}/$5" ;;
          '{{len .RepoTags}}') printf '%s\n' "${OLD_TAGS:-0}" ;;
        esac ;;
      "rm "*) [ -z "${RM_FAILS:-}" ] ;;
    esac ;;
  container) printf '%s\n' "${USERS:-}" ;;
esac
DOCKER
  chmod +x "${work}/bin/docker"
  PATH="${work}/bin:${PATH}"
  export DOCKER_LOG="${work}/docker.log"
  export STATE="${work}/state"
  : >"${DOCKER_LOG}"
  export NEW_ID=sha256:new
  printf 'sha256:old\n' >"${STATE}/the-tag"
}

teardown() {
  rm -rf "${work}"
}

# Prints the lines the stand-in docker logged that remove an image.
removals() {
  grep '^image rm' "${DOCKER_LOG}" || true
}

@test "the image the tag named before is removed when it has no tag and no container" {
  run sh "${script}" the-tag
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "Successfully built" ]]
  [[ "$(removals)" == "image rm sha256:old" ]]
}

@test "the replaced image is kept while another tag names it" {
  OLD_TAGS=1
  export OLD_TAGS
  run sh "${script}" the-tag
  [[ "${status}" -eq 0 ]]
  [[ -z "$(removals)" ]]
}

@test "the replaced image is kept while a container uses it" {
  USERS=myfoss-os-gate
  export USERS
  run sh "${script}" the-tag
  [[ "${status}" -eq 0 ]]
  [[ -z "$(removals)" ]]
}

@test "nothing is removed when the build gives the same id" {
  NEW_ID=sha256:old
  export NEW_ID
  run sh "${script}" the-tag
  [[ "${status}" -eq 0 ]]
  [[ -z "$(removals)" ]]
}

@test "a tag that named no image before removes nothing" {
  rm "${STATE}/the-tag"
  run sh "${script}" the-tag
  [[ "${status}" -eq 0 ]]
  [[ -z "$(removals)" ]]
}

@test "a failed build ends with its status and removes nothing" {
  BUILD_FAILS=3
  export BUILD_FAILS
  run --separate-stderr sh "${script}" the-tag
  [[ "${status}" -eq 3 ]]
  [[ "${stderr}" == "docker: build failed" ]]
  [[ -z "$(removals)" ]]
}

# Covers: shared-store R26
@test "the options go to docker build with the tag and the checkout as the context" {
  run sh "${script}" the-tag --quiet --platform linux/amd64
  [[ "${status}" -eq 0 ]]
  grep -qE '^build --provenance=false --tag the-tag --quiet --platform linux/amd64 /.*$' "${DOCKER_LOG}"
}

@test "a replaced image that can't be removed is reported and fails nothing" {
  RM_FAILS=1
  export RM_FAILS
  run --separate-stderr sh "${script}" the-tag
  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" == "build-image: could not remove the replaced image sha256:old" ]]
}

@test "Docker's build cache and images are never pruned" {
  run sh "${script}" the-tag
  run sh "${script}" the-tag --quiet
  [[ "$(grep -c '^build ' "${DOCKER_LOG}")" -eq 2 ]]
  run ! grep -q prune "${DOCKER_LOG}"
}
