# Covers: dev-image-scan R5; two-instances R5, R45
#
# scripts/apt-pin-versions against a scratch Dockerfile and a fake of
# Instance's library, whose shared call answers what the helper it runs would
# print from the versions a test gives, and logs what it was asked.

# Each case exports its variables for the fake library.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="${BATS_TEST_TMPDIR}"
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
  export LOG="${work}/log"
  : >"${LOG}"
  # shellcheck source=scripts/apt-pin-versions
  source scripts/apt-pin-versions
  # The script's own options and exit trap would hide a failure.
  set +u +o pipefail
  set -e
  # shellcheck disable=SC2329 # main calls these.
  instance::open() {
    printf 'open %s\n' "$*" >>"${LOG}"
  }
  # The shared call: it logs its arguments, and answers "<name> <candidate>"
  # for each of CURRENT, "name=version" a word, as the helper would; a failure
  # of the step, or of the release check, as STEP_STATUS says.
  # shellcheck disable=SC2329
  instance::shared() {
    local pin
    printf 'shared %s\n' "$*" >>"${LOG}"
    [[ "${STEP_STATUS:-0}" -eq 0 ]] || return "${STEP_STATUS}"
    for pin in ${CURRENT:-}; do
      printf '%s %s\n' "${pin%%=*}" "${pin#*=}"
    done
  }
}

# Covers: two-instances R45
@test "each pin is printed once, sorted, with the archive's version or - when it has none" {
  export CURRENT='curl=8.5.0-2ubuntu10.17 clang-18=1:18.1.3-1ubuntu1 zlib1g-dev=1:1.3.dfsg-3.1ubuntu2.3'

  run --separate-stderr main "${work}/Dockerfile"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "clang-18 1:18.1.3-1ubuntu1 1:18.1.3-1ubuntu1
curl 8.5.0-2ubuntu10.16 8.5.0-2ubuntu10.17
gcc-x86-64-linux-gnu 4:13.2.0-7ubuntu1 -
zlib1g-dev 1:1.3.dfsg-3.1ubuntu2.3 1:1.3.dfsg-3.1ubuntu2.3" ]]
}

# Covers: two-instances R5, R45
@test "the archives are asked once, in one step of the shared instance, which is the only instance it opens" {
  export CURRENT=''

  run --separate-stderr main "${work}/Dockerfile"

  [[ "$(<"${LOG}")" == "open shared
shared scripts/apt-archive-versions.sh -- sh scripts/apt-archive-versions.sh 24.04 clang-18 curl gcc-x86-64-linux-gnu zlib1g-dev" ]]
}

# Covers: two-instances R5
@test "it spells no docker command of its own" {
  run grep -nE '(^|[^[:alnum:]_./-])docker[[:space:]]' scripts/apt-pin-versions

  [[ "${status}" -eq 1 ]]
}

# Covers: two-instances R45
@test "a failed step fails the run and prints no versions" {
  export STEP_STATUS=1

  run --separate-stderr main "${work}/Dockerfile"

  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == *'apt-pin-versions: cannot read the archive'* ]]
}

# Covers: two-instances R45
@test "a base the shared instance does not run ends the run with the helper's line alone" {
  export STEP_STATUS=3

  run --separate-stderr main "${work}/Dockerfile"

  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" != *'cannot read the archive'* ]]
}

# Covers: two-instances R45
@test "the base's version is the one the Dockerfile's FROM ubuntu: line names, without its digest" {
  export CURRENT=''

  run --separate-stderr main "${work}/Dockerfile"

  grep -q ' sh scripts/apt-archive-versions.sh 24.04 ' "${LOG}"
}

@test "a missing Dockerfile or one with no FROM ubuntu: line fails and says so" {
  run --separate-stderr main "${work}/none"
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *'apt-pin-versions: no file '* ]]

  printf 'FROM scratch\n' >"${work}/Dockerfile"
  run --separate-stderr main "${work}/Dockerfile"
  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *'no FROM ubuntu: line in'* ]]
}
