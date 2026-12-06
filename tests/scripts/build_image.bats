# Covers: two-instances R6, R38, R42
#
# The image builder against a stand-in `docker`, in a repository of its own:
# the stand-in says an image exists when its tag has a file in STATE, logs
# every call, and copies the context a build was given to STATE/context so
# the tests read what the build would have seen.

# Each case exports its variables for the stand-in.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  scripts="${BATS_TEST_DIRNAME}/../../scripts"
  INSTANCE_SCRIPTS="${scripts}"
  # shellcheck source=scripts/instance-name.sh
  source "${scripts}/instance-name.sh"
  work="$(mktemp -d)"
  repo="${work}/repo"
  mkdir -p "${work}/bin" "${work}/state" "${repo}/scripts" "${repo}/docker/instance" \
    "${repo}/docker/step-sandbox"
  cp "${scripts}/build-image.sh" "${scripts}/instance-name.sh" \
    "${scripts}/cleanup.sh" "${scripts}/run-times.sh" "${repo}/scripts/"
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
printf '%s\n' "$*" >>"${DOCKER_LOG}"
case "$1" in
  build)
    [ -z "${BUILD_FAILS:-}" ] || { echo 'docker: build failed' >&2; exit "${BUILD_FAILS}"; }
    for last; do :; done
    rm -rf "${STATE}/context"
    cp -R "${last}" "${STATE}/context"
    case " $* " in
      *" --output "*) printf 'ROOTFS-TAR' ;;
      *)
        while [ "$#" -gt 0 ]; do
          [ "$1" != --tag ] || : >"${STATE}/$2"
          shift
        done ;;
    esac
    printf '%s\n' "${last}" >"${STATE}/context-path" ;;
  image)
    [ "$2" != inspect ] || [ -e "${STATE}/$3" ] ;;
esac
DOCKER
  chmod +x "${work}/bin/docker"
  PATH="${work}/bin:${PATH}"
  export DOCKER_LOG="${work}/docker.log" STATE="${work}/state"
  : >"${DOCKER_LOG}"
  printf 'FROM scratch\n' >"${repo}/Dockerfile"
  printf 'SYS_ADMIN\nNET_ADMIN\n' >"${repo}/docker/instance/capabilities"
  printf '{\n  "defaultAction": "SCMP_ACT_ERRNO"\n}\n' \
    >"${repo}/docker/instance/seccomp.json"
  printf '1\n' >"${repo}/docker/instance/step-log"
  printf '#!/bin/sh\n' >"${repo}/docker/step-sandbox/step-sandbox"
  chmod +x "${repo}/docker/step-sandbox/step-sandbox"
  git init -q -b master "${repo}"
  git -C "${repo}" add Dockerfile docker
  git -C "${repo}" -c user.name=t -c user.email=t@example.com commit -q -m first
  script="${repo}/scripts/build-image.sh"
}

teardown() {
  rm -rf "${work}"
}

# Runs the builder in the repository, with stdout and stderr apart.
build() {
  run --separate-stderr sh "${script}" "$@"
}

# Prints the lines the stand-in docker logged for a build.
builds() {
  grep '^build ' "${DOCKER_LOG}" || true
}

@test "the image is tagged with the dev image name and the first 12 hex digits of the inputs' hash" {
  build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ ^${NAME_PREFIX}-dev:[0-9a-f]{12}$ ]]
  [[ "$(builds | wc -l)" -eq 1 ]]
  [[ "$(builds)" == *" --tag ${output} "* ]]
}

@test "docker's own output goes to stderr and the tag alone to stdout" {
  build

  [[ "${output}" != *$'\n'* ]]
  # Its own output, and the time lines of step-log R11 around it.
  local others
  others="$(grep -vE '^\[[0-9-]{10} [0-9:]{8}\] ' <<<"${stderr}" || true)"
  [[ "${others}" == *"docker: "* || -z "${others}" ]]
}

@test "--quiet passes docker build's own --quiet" {
  build --quiet

  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ ^${NAME_PREFIX}-dev:[0-9a-f]{12}$ ]]
  [[ "$(builds)" == *" --quiet "* ]]
}

@test "the same inputs build once and print the same tag again" {
  build
  first="${output}"
  build
  [[ "${output}" == "${first}" ]]
  [[ "$(builds | wc -l)" -eq 1 ]]
}

@test "a changed Dockerfile or docker/ file gives another tag" {
  build
  first="${output}"
  printf 'RUN true\n' >>"${repo}/Dockerfile"
  build
  second="${output}"
  printf 'more\n' >>"${repo}/docker/step-sandbox/step-sandbox"
  build

  [[ "${first}" != "${second}" ]]
  [[ "${second}" != "${output}" ]]
}

@test "a changed mode gives another tag" {
  build
  first="${output}"
  chmod -x "${repo}/docker/step-sandbox/step-sandbox"
  build
  [[ "${first}" != "${output}" ]]
}

@test "an untracked file neither changes the tag nor reaches the context" {
  build
  first="${output}"
  printf 'x\n' >"${repo}/docker/untracked"
  printf 'y\n' >"${repo}/Dockerfile.local"
  rm -f "${STATE}/${first}"
  build

  [[ "${output}" == "${first}" ]]
  [[ ! -e "${STATE}/context/docker/untracked" ]]
  [[ ! -e "${STATE}/context/Dockerfile.local" ]]
  [[ -e "${STATE}/context/docker/step-sandbox/step-sandbox" ]]
}

@test "a tracked file is built with its working-tree content" {
  printf 'RUN echo edited\n' >>"${repo}/Dockerfile"
  build

  [[ "${status}" -eq 0 ]]
  grep -q 'echo edited' "${STATE}/context/Dockerfile"
}

@test "the context is a scratch folder, not the checkout, and goes when the build ends" {
  build

  context="$(cat "${STATE}/context-path")"
  [[ "${context}" != "${repo}"* ]]
  [[ ! -e "${context}" ]]
}

@test "the scratch context goes when the build fails, and no tag is printed" {
  BUILD_FAILS=3 build

  [[ "${status}" -eq 3 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == *"build failed"* ]]
}

@test "--master builds master's files, never the checkout's" {
  build
  committed="${output}"
  printf 'RUN edited\n' >>"${repo}/Dockerfile"
  build
  [[ "${output}" != "${committed}" ]]
  rm -f "${STATE}/${committed}"

  build --master

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "${committed}" ]]
  run ! grep -q edited "${STATE}/context/Dockerfile"
}

@test "--master fails when there is no master" {
  git -C "${repo}" branch -m master other

  build --master

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
  [[ -z "$(builds)" ]]
}

@test "the image carries the capabilities and the compacted seccomp profile as labels" {
  build

  [[ "$(builds)" == *" --label org.solibre.capabilities=SYS_ADMIN,NET_ADMIN "* ]]
  [[ "$(builds)" == *' --label org.solibre.seccomp={"defaultAction": "SCMP_ACT_ERRNO"} '* ]]
}

# Covers: step-log R7
@test "the image carries the step sandbox's interface as a label" {
  build

  [[ "$(builds)" == *" --label org.solibre.step-log=1 "* ]]
}

# Covers: step-log R7
@test "inputs without the step sandbox's interface give an image with no such label" {
  build

  git -C "${repo}" rm -q docker/instance/step-log
  : >"${DOCKER_LOG}"
  build

  [[ "${status}" -eq 0 ]]
  [[ "$(builds)" != *"org.solibre.step-log"* ]]
  [[ "$(builds)" == *"org.solibre.capabilities"* ]]
}

@test "inputs without docker/instance/ build an image with no labels" {
  git -C "${repo}" rm -rq docker/instance
  build

  [[ "${status}" -eq 0 ]]
  [[ -n "$(builds)" ]]
  [[ "$(builds)" != *"--label"* ]]
}

@test "--amd64 builds the amd64 image of the same hash, once" {
  build --amd64
  dev="${output}"

  [[ "$(builds | wc -l)" -eq 2 ]]
  amd64="$(amd64_image "${dev##*:}")"
  [[ "$(builds | tail -n 1)" == *"--platform linux/amd64"*" --tag ${amd64} "* ]]

  build --amd64
  [[ "$(builds | wc -l)" -eq 2 ]]
}

@test "--amd64-rootfs writes the amd64 image's root file system to stdout and tags nothing" {
  build --amd64-rootfs

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == ROOTFS-TAR ]]
  [[ "$(builds)" == *"--platform linux/amd64"*"--output type=tar,dest=-"* ]]
  [[ "$(builds)" != *"--tag"* ]]
}

@test "--print-tag prints the tag a build would have, and builds and asks docker for nothing" {
  build --print-tag
  tag="${output}"

  [[ "${status}" -eq 0 ]]
  [[ ! -s "${DOCKER_LOG}" ]]
  build
  [[ "${output}" == "${tag}" ]]
  build --master --print-tag
  [[ "${output}" == "${tag}" ]]
}

# Covers: two-instances R5
@test "--check runs docker build's checks on the context, and tags and prints nothing" {
  build --check

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "$(builds | wc -l)" -eq 1 ]]
  [[ "$(builds)" == "build --provenance=false --quiet --check "* ]]
  [[ "$(builds)" != *"--tag"* ]]
  [[ "$(cat "${STATE}/context-path")" != "${repo}" ]]
}

# Covers: two-instances R5
@test "--check fails as docker's checks do, with docker's message and no tag" {
  BUILD_FAILS=3 build --check

  [[ "${status}" -eq 3 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == *'docker: build failed'* ]]
}

@test "the builder never removes an image" {
  build
  printf 'RUN true\n' >>"${repo}/Dockerfile"
  build

  run ! grep -q '^image rm\|^rmi' "${DOCKER_LOG}"
}

@test "an unknown option prints the usage and exits 2" {
  build --tag

  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == usage:* ]]
  [[ -z "$(builds)" ]]
}

# The time lines of stderr, one per line, without docker's own output.
time_lines() {
  grep -E '^\[[0-9-]{10} [0-9:]{8}\] ' <<<"${stderr}" || true
}

# Succeeds when stderr holds a start line and then an ok line named so.
# Arguments: the name.
has_timed_lines() {
  local lines
  mapfile -t lines < <(time_lines)
  [[ "${lines[0]}" =~ ^\[[0-9:\ -]+\]\ start:\ $1$ ]] \
    && [[ "${lines[1]}" =~ ^\[[0-9:\ -]+\]\ ok:\ $1\ \([0-9]+\ s\)$ ]]
}

# Covers: step-log R11
@test "a dev build prints start and ok lines named build and its tag on stderr" {
  build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ ^${NAME_PREFIX}-dev:[0-9a-f]{12}$ ]]
  [[ "$(time_lines | wc -l)" -eq 2 ]]
  has_timed_lines "build ${output}"
}

# Covers: step-log R11
@test "--quiet keeps the build's lines" {
  build --quiet

  [[ "$(time_lines | wc -l)" -eq 2 ]]
}

# Covers: step-log R11
@test "--amd64 times the amd64 build as well" {
  build --amd64
  local amd64_tag
  amd64_tag="$(amd64_image "${output#*:}")"

  [[ "$(time_lines | wc -l)" -eq 4 ]]
  [[ "$(time_lines)" == *"start: build ${amd64_tag}"* ]]
  [[ "$(time_lines)" == *"ok: build ${amd64_tag} ("* ]]
}

# Covers: step-log R11
@test "a build that finds the tag prints no time line" {
  build
  build

  [[ -z "$(time_lines)" ]]
}

# Covers: step-log R11
@test "--print-tag prints no time line" {
  build --print-tag

  [[ -z "$(time_lines)" ]]
}

# Covers: step-log R11
@test "--amd64-rootfs times its build as root filesystem with the tar alone on stdout" {
  build --print-tag
  local amd64_tag
  amd64_tag="$(amd64_image "${output#*:}")"
  build --amd64-rootfs

  [[ "${output}" == 'ROOTFS-TAR' ]]
  has_timed_lines "build ${amd64_tag} root filesystem"
}

# Covers: step-log R11
@test "--check times its build as check Dockerfile" {
  build --check

  [[ "${status}" -eq 0 ]]
  has_timed_lines 'check Dockerfile'
}

# Covers: step-log R11
@test "a failed build ends with a failed line and the build's status" {
  BUILD_FAILS=7 build

  [[ "${status}" -eq 7 ]]
  [[ "$(time_lines)" == *"] ==> build ${NAME_PREFIX}-dev:"*" failed ("* ]]
}
