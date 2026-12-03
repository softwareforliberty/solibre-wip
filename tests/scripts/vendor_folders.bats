# Covers: shared-store R10, R48
#
# The names and mounts of the store's vendor folders: one per pin, from each
# package's get.sh, and the tidy cache's.

setup() {
  work="$(mktemp -d)"
  script="${BATS_TEST_DIRNAME}/../../scripts/vendor-folders.sh"
  mkdir -p "${work}/vendor/libs/org.a" "${work}/vendor/kernel/org.b"
  printf '#!/bin/sh\n# first\nVERSION=1.2\n' >"${work}/vendor/libs/org.a/get.sh"
  printf '#!/bin/sh\nVERSION=6.12-rc1\nURL=x\n' \
    >"${work}/vendor/kernel/org.b/get.sh"
}

teardown() {
  rm -rf "${work}"
}

# Prints the first 12 hex digits of the SHA-256 of a file.
hash12() {
  sha256sum "$1" | cut -c1-12
}

# Runs the script in the scratch checkout, as the Makefile does at the root.
folders() {
  cd "${work}" || return
  run "${script}" "$@"
}

@test "a folder's name holds the package, its version and the hash of its get.sh" {
  folders vendor/libs/org.a
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "vendor/libs/org.a org.a@1.2-$(hash12 "${work}/vendor/libs/org.a/get.sh")" ]]
}

@test "each package dir gets a line, in the order given" {
  folders vendor/kernel/org.b vendor/libs/org.a
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "vendor/kernel/org.b org.b@6.12-rc1-$(hash12 "${work}/vendor/kernel/org.b/get.sh")" ]]
  [[ "${lines[1]}" == "vendor/libs/org.a "* ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "a changed comment in get.sh makes a new folder with the same version" {
  folders vendor/libs/org.a
  before="${output}"
  printf '# a second comment\n' >>"${work}/vendor/libs/org.a/get.sh"
  folders vendor/libs/org.a
  [[ "${output}" != "${before}" ]]
  [[ "${output}" == "vendor/libs/org.a org.a@1.2-"* ]]
}

@test "two checkouts whose get.sh is the same name the same folder" {
  folders vendor/libs/org.a
  first="${output}"
  mkdir -p "${work}/other/vendor/libs/org.a"
  cp "${work}/vendor/libs/org.a/get.sh" "${work}/other/vendor/libs/org.a/get.sh"
  cd "${work}/other" || return
  run "${script}" vendor/libs/org.a
  [[ "${output}" == "${first}" ]]
}

@test "another worktree's package dir, given by its path, gets the same folder" {
  folders vendor/libs/org.a
  first="${output#* }"
  mkdir -p "${work}/elsewhere"
  cd "${work}/elsewhere" || return
  run "${script}" "${work}/vendor/libs/org.a"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "${work}/vendor/libs/org.a ${first}" ]]
}

@test "--mounts prints a read-only subpath mount of the store for each package dir" {
  folders --mounts vendor/libs/org.a vendor/kernel/org.b
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "--mount" ]]
  [[ "${lines[1]}" == "type=volume,src=myfoss-os-store,dst=/os/vendor/libs/org.a/src,volume-subpath=vendor/org.a@1.2-$(hash12 "${work}/vendor/libs/org.a/get.sh"),readonly" ]]
  [[ "${lines[2]}" == "--mount" ]]
  [[ "${lines[3]}" == "type=volume,src=myfoss-os-store,dst=/os/vendor/kernel/org.b/src,volume-subpath=vendor/org.b@6.12-rc1-$(hash12 "${work}/vendor/kernel/org.b/get.sh"),readonly" ]]
  [[ "${#lines[@]}" -eq 4 ]]
}

@test "every vendor mount is read-only" {
  folders --mounts vendor/libs/org.a vendor/kernel/org.b
  [[ "$(printf '%s\n' "${output}" | grep -c '^type=volume')" -eq 2 ]]
  [[ "$(printf '%s\n' "${output}" | grep -c 'readonly$')" -eq 2 ]]
}

@test "--tidy-cache prints the writable subpath mount of tidy-cache" {
  run "${script}" --tidy-cache
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "--mount" ]]
  [[ "${lines[1]}" == "type=volume,src=myfoss-os-store,dst=/tidy-cache,volume-subpath=tidy-cache" ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "a get.sh with no VERSION line fails and names the package" {
  printf '#!/bin/sh\nURL=x\n' >"${work}/vendor/libs/org.a/get.sh"
  folders vendor/libs/org.a
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "vendor-folders: no VERSION= line in vendor/libs/org.a/get.sh" ]]
}

@test "--mounts of a get.sh with no VERSION line fails the same way" {
  printf '#!/bin/sh\nURL=x\n' >"${work}/vendor/libs/org.a/get.sh"
  folders --mounts vendor/libs/org.a
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "vendor-folders: no VERSION= line in vendor/libs/org.a/get.sh" ]]
}

@test "a package dir with no get.sh fails and names it" {
  folders vendor/libs/nothing
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "vendor-folders: no get.sh in vendor/libs/nothing" ]]
}

@test "no argument prints the usage and exits 2" {
  run "${script}"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: vendor-folders.sh <package dir>... | --mounts <package dir>... | --tidy-cache" ]]
}

@test "--mounts with no package dir prints the usage and exits 2" {
  run "${script}" --mounts
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: vendor-folders.sh <package dir>... | --mounts <package dir>... | --tidy-cache" ]]
}
