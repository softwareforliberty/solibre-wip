# Covers: dev-image-scan R5
#
# scripts/apt-pin-versions against a scratch Dockerfile and a stand-in
# docker, which answers apt-cache policy from the versions a test gives.

# Each case exports its variables for the stand-in docker.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="${BATS_TEST_TMPDIR}"
  mkdir -p "${work}/bin"
  cat >"${work}/Dockerfile" <<'DOCKERFILE'
# A comment naming gone=1.0 is no pin.
FROM ubuntu:24.04@sha256:2198e4c65076e9cb0b3d695219df667c0e3b0072da64ca3c2648aca17dcecaf5 AS dev
ENV CGO_ENABLED=0
ARG tool=2.0
RUN apt-get install -y --no-install-recommends \
    curl=8.5.0-2ubuntu10.16 \
    clang-18=1:18.1.3-1ubuntu1 \
    zlib1g-dev=1:1.3.dfsg-3.1ubuntu2.3 \
    && base=1251108b619a39c5724b6c5c7efdea58ed42588f0ce983b6fc8f6687968db84e
RUN cross="gcc-x86-64-linux-gnu=4:13.2.0-7ubuntu1 curl=8.5.0-2ubuntu10.16"
DOCKERFILE
  # The stand-in records its arguments and prints apt-cache policy's answer
  # for each package in CURRENT, "name=version" a word; others it lacks.
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
printf '%s\n' "$*" >>"${DOCKER_LOG}"
[ -z "${DOCKER_FAILS:-}" ] || exit 1
for pin in ${CURRENT}; do
  printf '%s:\n  Installed: (none)\n  Candidate: %s\n' "${pin%%=*}" "${pin#*=}"
done
DOCKER
  chmod +x "${work}/bin/docker"
  export PATH="${work}/bin:${PATH}" DOCKER_LOG="${work}/docker.log"
}

@test "each pin is printed once, sorted, with the archive's version or - when it has none" {
  export CURRENT='curl=8.5.0-2ubuntu10.17 clang-18=1:18.1.3-1ubuntu1 zlib1g-dev=1:1.3.dfsg-3.1ubuntu2.3'

  run --separate-stderr scripts/apt-pin-versions "${work}/Dockerfile"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "clang-18 1:18.1.3-1ubuntu1 1:18.1.3-1ubuntu1
curl 8.5.0-2ubuntu10.16 8.5.0-2ubuntu10.17
gcc-x86-64-linux-gnu 4:13.2.0-7ubuntu1 -
zlib1g-dev 1:1.3.dfsg-3.1ubuntu2.3 1:1.3.dfsg-3.1ubuntu2.3" ]]
}

@test "the archive is the base image's, read once, with the network" {
  export CURRENT=''

  run --separate-stderr scripts/apt-pin-versions "${work}/Dockerfile"

  [[ "$(wc -l <"${DOCKER_LOG}")" -eq 1 ]]
  grep -q '^run --rm ubuntu:24.04@sha256:2198e4c65076e9cb0b3d695219df667c0e3b0072da64ca3c2648aca17dcecaf5 ' \
    "${DOCKER_LOG}"
  grep -q ' clang-18 curl gcc-x86-64-linux-gnu zlib1g-dev$' "${DOCKER_LOG}"
}

@test "a failed container fails the run and prints no versions" {
  export DOCKER_FAILS=1

  run --separate-stderr scripts/apt-pin-versions "${work}/Dockerfile"

  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == *'apt-pin-versions: cannot read the archive'* ]]
}
