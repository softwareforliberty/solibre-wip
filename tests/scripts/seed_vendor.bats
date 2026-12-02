# Covers: parallel-checkouts R8, R9, R10, R11, R12, R14; gate-speed R15
#
# The seeder's host half against a stub `docker` that logs each call, and its
# container half run directly, with SEED_ROOT in a scratch folder and a stub
# PYTHON in place of tools.vendortree.

# Each case exports its variables for the stub docker the seeder runs.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  script="${BATS_TEST_DIRNAME}/../../scripts/seed-vendor.sh"
  mkdir -p "${work}/bin" "${work}/repo" "${work}/seed"
  export DOCKER_LOG="${work}/docker.log"
  : >"${DOCKER_LOG}"
  # Lists the volumes of EXISTING that its arguments name, and fails when one
  # isn't there, as `docker volume inspect` does.
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
printf '%s\n' "$*" >>"${DOCKER_LOG}"
case "$1 $2" in
  "volume inspect")
    shift 4
    status=0
    for name in "$@"; do
      case " ${EXISTING:-} " in
        *" ${name} "*) printf '%s\n' "${name}" ;;
        *) status=1 ;;
      esac
    done
    exit "${status}"
    ;;
esac
case "$1" in
  run) exit "${RUN_STATUS:-0}" ;;
  *) exit 99 ;;
esac
DOCKER
  # Copies as cp does, or fails when STUB_CP_FAILS is set.
  cat >"${work}/bin/cp" <<'CP'
#!/bin/sh
[ -z "${STUB_CP_FAILS:-}" ] || exit 1
exec /bin/cp "$@"
CP
  chmod +x "${work}/bin/docker" "${work}/bin/cp"
  PATH="${work}/bin:${PATH}"
  # Stands for the image's python: records whether the volume's stamp exists
  # when the check runs, and fails or changes the main stamp on request.
  cat >"${work}/python" <<'PYTHON'
#!/bin/sh
own="$4"
if [ -e "${own}/.get-version" ]; then
  echo "stamp present at check" >>"${STUB_LOG}"
else
  echo "no stamp at check" >>"${STUB_LOG}"
fi
echo "$*" >>"${STUB_LOG}"
[ -z "${STUB_CHANGE_STAMP:-}" ] || printf 'other\n' >"${STUB_MAIN_STAMP}"
[ -z "${STUB_CHECK_FAILS:-}" ]
PYTHON
  chmod +x "${work}/python"
  export STUB_LOG="${work}/python.log"
  : >"${STUB_LOG}"
}

teardown() {
  rm -rf "${work}"
}

# Runs the host half in the scratch repository, leaving out of stderr the
# start and end lines of its run (run_times.bats tests them), which it keeps
# in run_lines.
host() {
  cd "${work}/repo" || return
  run --separate-stderr "${TEST_SHELL:-sh}" "${script}" "$@"
  run_lines="$(grep -E '^\[[0-9-]{10} [0-9:]{8}\] ' <<<"${stderr}" || true)"
  stderr="$(grep -vE '^\[[0-9-]{10} [0-9:]{8}\] ' <<<"${stderr}" || true)"
}

@test "the host's run prints its start and end with the date and time" {
  host img

  [[ "${run_lines}" =~ ^\[[0-9-]{10}\ [0-9:]{8}\]\ start:\ seed-vendor$'\n'\[[0-9-]{10}\ [0-9:]{8}\]\ ok:\ seed-vendor\ \([0-9]+\ s\)$ ]]
}

# Makes a package in the scratch repository, pinned at the given version, with
# a main volume at the given stamp and an own volume that is empty.
package() {
  local pkg="$1" pin="$2" stamp="$3"
  mkdir -p "${work}/repo/${pkg}" "${work}/seed/${pkg}/main" "${work}/seed/${pkg}/own"
  printf '#!/bin/sh\nset -eu\n\nVERSION=%s\nFETCH=1\n' "${pin}" >"${work}/repo/${pkg}/get.sh"
  mkdir -p "${work}/seed/${pkg}/main/sub"
  printf 'content\n' >"${work}/seed/${pkg}/main/file"
  printf 'nested\n' >"${work}/seed/${pkg}/main/sub/inner"
  printf 'record\n' >"${work}/seed/${pkg}/main/.get-release"
  ln -s file "${work}/seed/${pkg}/main/link"
  chmod 750 "${work}/seed/${pkg}/main/file"
  if [[ -n "${stamp}" ]]; then
    printf '%s\n' "${stamp}" >"${work}/seed/${pkg}/main/.get-version"
  fi
}

# Runs the container half in the scratch repository.
container() {
  cd "${work}/repo" || return
  run --separate-stderr env SEED_ROOT="${work}/seed" PYTHON="${work}/python" \
    STUB_MAIN_STAMP="${work}/seed/${stamp_package:-none}/main/.get-version" \
    "${TEST_SHELL:-sh}" "${script}" --copy "$@"
}

# Asserts the seed of vendor/libs/org.a failed softly and left its volume empty.
seed_failed_and_emptied() {
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "seeding vendor/libs/org.a 1.2 from myfoss-os-vendor-libs-org.a"$'\n'"seeding vendor/libs/org.a failed; it will be downloaded" ]]
  [[ -z "$(ls -A "${work}/seed/vendor/libs/org.a/own")" ]]
}

# Covers: parallel-checkouts R8
@test "no docker call is made when every pair names one volume twice" {
  host img vendor/a vol-a vol-a vendor/b vol-b vol-b

  [[ "${status}" -eq 0 ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R8
@test "no docker call is made without packages" {
  host img

  [[ "${status}" -eq 0 ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

@test "an argument count that isn't one plus a multiple of three is a usage error" {
  host
  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == 'usage: seed-vendor.sh <image> [<package dir> <main volume> <own volume>]...' ]]

  host img vendor/a vol-a
  [[ "${status}" -eq 2 ]]

  host img vendor/a vol-a vol-a-x vendor/b
  [[ "${status}" -eq 2 ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R10
@test "the main volumes are inspected first, in one call, in the order given" {
  export EXISTING="vol-a vol-b"

  host img vendor/a vol-a vol-a-x vendor/b vol-b vol-b-x

  [[ "${status}" -eq 0 ]]
  [[ "$(sed -n 1p "${DOCKER_LOG}")" == "volume inspect --format {{.Name}} vol-a vol-b" ]]
  [[ "$(grep -c '^volume' "${DOCKER_LOG}")" -eq 1 ]]
}

# Covers: parallel-checkouts R10
@test "a package whose pair names one volume twice leaves the others to seed" {
  export EXISTING="vol-b"

  host img vendor/a vol-a vol-a vendor/b vol-b vol-b-x

  [[ "$(sed -n 1p "${DOCKER_LOG}")" == "volume inspect --format {{.Name}} vol-b" ]]
  run grep -c ' vol-a' "${DOCKER_LOG}"
  [[ "${output}" -eq 0 ]]
}

# Covers: parallel-checkouts R10
@test "no container runs when no main volume exists" {
  export EXISTING=""

  host img vendor/a vol-a vol-a-x

  [[ "${status}" -eq 0 ]]
  [[ "$(wc -l <"${DOCKER_LOG}")" -eq 1 ]]
  [[ "$(sed -n 1p "${DOCKER_LOG}")" == volume* ]]
}

# Covers: parallel-checkouts R10, R11
@test "one offline container mounts only the existing main volumes, read-only" {
  export EXISTING="vol-b"

  host img vendor/a vol-a vol-a-x vendor/b vol-b vol-b-x

  run grep '^run ' "${DOCKER_LOG}"
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${output}" == *" --network none "* ]]
  [[ "${output}" == *" -v vol-b:/seed/vendor/b/main:ro "* ]]
  [[ "${output}" == *" -v vol-b-x:/seed/vendor/b/own "* ]]
  [[ "${output}" != *vol-a* ]]
  [[ "${output}" == *" img sh scripts/seed-vendor.sh --copy vendor/b vol-b" ]]
}

# Covers: gate-speed R15
@test "the seeding container is named after the seeder, its pid and the checkout's suffix" {
  printf 'gitdir: elsewhere\n' >"${work}/repo/.git"
  local suffix
  suffix="$(sh "${BATS_TEST_DIRNAME}/../../scripts/checkout-suffix.sh" "${work}/repo")"
  export EXISTING="vol-a"

  host img vendor/a vol-a vol-a-x

  run grep '^run ' "${DOCKER_LOG}"
  [[ "${output}" =~ \ --name\ myfoss-os-seed-vendor-p[0-9]+${suffix}\ img\  ]]
}

# Covers: parallel-checkouts R11
@test "every mount of a main volume is read-only, and the repository too" {
  export EXISTING="vol-a vol-b"

  host img vendor/a vol-a vol-a-x vendor/b vol-b vol-b-x

  run grep '^run ' "${DOCKER_LOG}"
  [[ "${output}" == "run --rm --network none -v ${work}/repo:/os:ro -w /os "* ]]
  read -ra words <<<"${output}"
  local mounts=0 word
  for word in "${words[@]}"; do
    if [[ "${word}" == vol-a:* || "${word}" == vol-b:* ]]; then
      [[ "${word}" == *:ro ]]
      mounts=$((mounts + 1))
    fi
  done
  [[ "${mounts}" -eq 2 ]]
  run grep -c -e ':/seed/[^ ]*/own:ro' "${DOCKER_LOG}"
  [[ "${output}" -eq 0 ]]
}

# Covers: parallel-checkouts R12
@test "the exit status is 0 whatever the container's status" {
  export EXISTING="vol-a" RUN_STATUS=5

  host img vendor/a vol-a vol-a-x

  [[ "${status}" -eq 0 ]]
}

# Covers: parallel-checkouts R12
@test "the exit status is 0 when no volume can be inspected" {
  export EXISTING=""

  host img vendor/a vol-a vol-a-x

  [[ "${status}" -eq 0 ]]
}

# Covers: parallel-checkouts R11, R14
@test "a main volume at the pinned version is copied, but for its stamp, then checked, then stamped" {
  package vendor/libs/org.a 1.2 1.2

  container vendor/libs/org.a myfoss-os-vendor-libs-org.a

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "seeding vendor/libs/org.a 1.2 from myfoss-os-vendor-libs-org.a" ]]
  own="${work}/seed/vendor/libs/org.a/own"
  [[ "$(<"${own}/file")" == content ]]
  [[ "$(<"${own}/sub/inner")" == nested ]]
  [[ "$(<"${own}/.get-release")" == record ]]
  [[ -L "${own}/link" && "$(readlink "${own}/link")" == file ]]
  [[ "$(stat -c %a "${own}/file")" == 750 ]]
  [[ "$(stat -c %Y "${own}/file")" == "$(stat -c %Y "${work}/seed/vendor/libs/org.a/main/file")" ]]
  [[ "$(<"${own}/.get-version")" == 1.2 ]]
  [[ "$(<"${STUB_LOG}")" == "no stamp at check"$'\n'"-m tools.vendortree check ${own}" ]]
}

# Covers: parallel-checkouts R11
@test "the main volume is left as it was" {
  package vendor/libs/org.a 1.2 1.2
  before="$(cd "${work}/seed/vendor/libs/org.a/main" && find . | sort)"

  container vendor/libs/org.a vol

  [[ "$(cd "${work}/seed/vendor/libs/org.a/main" && find . | sort)" == "${before}" ]]
}

# Covers: parallel-checkouts R11
@test "a stamp that differs from the pin copies nothing" {
  package vendor/libs/org.a 1.2 1.1

  container vendor/libs/org.a vol

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ -z "$(ls -A "${work}/seed/vendor/libs/org.a/own")" ]]
  [[ ! -s "${STUB_LOG}" ]]
}

# Covers: parallel-checkouts R11
@test "a main volume without a stamp copies nothing" {
  package vendor/libs/org.a 1.2 ""

  container vendor/libs/org.a vol

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ -z "$(ls -A "${work}/seed/vendor/libs/org.a/own")" ]]
}

# Covers: parallel-checkouts R11
@test "a package whose get.sh has no VERSION line is skipped" {
  package vendor/libs/org.a 1.2 1.2
  printf '#!/bin/sh\n' >"${work}/repo/vendor/libs/org.a/get.sh"

  container vendor/libs/org.a vol

  [[ -z "${output}" ]]
  [[ -z "$(ls -A "${work}/seed/vendor/libs/org.a/own")" ]]
}

# Covers: parallel-checkouts R9
@test "an own volume with a stamp is skipped" {
  package vendor/libs/org.a 1.2 1.2
  printf '1.2\n' >"${work}/seed/vendor/libs/org.a/own/.get-version"
  printf 'mine\n' >"${work}/seed/vendor/libs/org.a/own/kept"

  container vendor/libs/org.a vol

  [[ -z "${output}" ]]
  [[ "$(<"${work}/seed/vendor/libs/org.a/own/kept")" == mine ]]
  [[ ! -e "${work}/seed/vendor/libs/org.a/own/file" ]]
  [[ ! -s "${STUB_LOG}" ]]
}

# Covers: parallel-checkouts R9
@test "an own volume without a stamp is emptied and seeded again" {
  package vendor/libs/org.a 1.2 1.2
  printf 'half\n' >"${work}/seed/vendor/libs/org.a/own/leftover"
  printf 'half\n' >"${work}/seed/vendor/libs/org.a/own/.hidden-leftover"
  mkdir "${work}/seed/vendor/libs/org.a/own/old-dir"

  container vendor/libs/org.a vol

  own="${work}/seed/vendor/libs/org.a/own"
  [[ ! -e "${own}/leftover" && ! -e "${own}/.hidden-leftover" && ! -e "${own}/old-dir" ]]
  [[ "$(<"${own}/file")" == content ]]
  [[ "$(<"${own}/.get-version")" == 1.2 ]]
}

# Covers: parallel-checkouts R12, R14
@test "a failing check empties the volume and says it will be downloaded" {
  package vendor/libs/org.a 1.2 1.2
  export STUB_CHECK_FAILS=1

  container vendor/libs/org.a myfoss-os-vendor-libs-org.a

  seed_failed_and_emptied
}

# Covers: parallel-checkouts R12, R14
@test "a failing copy empties the volume, runs no check and writes no stamp" {
  package vendor/libs/org.a 1.2 1.2
  export STUB_CP_FAILS=1

  container vendor/libs/org.a myfoss-os-vendor-libs-org.a

  seed_failed_and_emptied
  [[ ! -s "${STUB_LOG}" ]]
}

# Covers: parallel-checkouts R11, R12
@test "a main stamp that changed during the copy fails the seed, with no stamp written" {
  package vendor/libs/org.a 1.2 1.2
  export STUB_CHANGE_STAMP=1
  stamp_package=vendor/libs/org.a

  container vendor/libs/org.a vol

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"seeding vendor/libs/org.a failed; it will be downloaded" ]]
  [[ -z "$(ls -A "${work}/seed/vendor/libs/org.a/own")" ]]
}

# Covers: parallel-checkouts R9, R12
@test "packages are seeded in turn, and a failed one doesn't stop the next" {
  package vendor/libs/org.a 1.2 1.2
  package vendor/libs/org.b 3.0 3.0
  printf '#!/bin/sh\nexit 1\n' >"${work}/python"
  chmod +x "${work}/python"

  container vendor/libs/org.a vol-a vendor/libs/org.b vol-b

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "seeding vendor/libs/org.a 1.2 from vol-a" ]]
  [[ "${lines[1]}" == "seeding vendor/libs/org.a failed; it will be downloaded" ]]
  [[ "${lines[2]}" == "seeding vendor/libs/org.b 3.0 from vol-b" ]]
  [[ "${lines[3]}" == "seeding vendor/libs/org.b failed; it will be downloaded" ]]
}

@test "the container half with an odd number of arguments is a usage error" {
  container vendor/libs/org.a

  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == 'usage: seed-vendor.sh --copy [<package dir> <main volume>]...' ]]
}
