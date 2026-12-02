# Covers: shared-store R10
#
# The names of the vendor volumes: one per pin, from each package's get.sh.

setup() {
  work="$(mktemp -d)"
  script="${BATS_TEST_DIRNAME}/../../scripts/vendor-volumes.sh"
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
volumes() {
  cd "${work}" || return
  run "${script}" "$@"
}

@test "a volume's name holds the package, its version and the hash of its get.sh" {
  volumes vendor/libs/org.a
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "vendor/libs/org.a myfoss-os-vendor-libs-org.a-1.2-$(hash12 "${work}/vendor/libs/org.a/get.sh")" ]]
}

@test "each package dir gets a line, in the order given" {
  volumes vendor/kernel/org.b vendor/libs/org.a
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "vendor/kernel/org.b myfoss-os-vendor-kernel-org.b-6.12-rc1-$(hash12 "${work}/vendor/kernel/org.b/get.sh")" ]]
  [[ "${lines[1]}" == "vendor/libs/org.a "* ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "a changed comment in get.sh makes a new name with the same version" {
  volumes vendor/libs/org.a
  before="${output}"
  printf '# a second comment\n' >>"${work}/vendor/libs/org.a/get.sh"
  volumes vendor/libs/org.a
  [[ "${output}" != "${before}" ]]
  [[ "${output}" == "vendor/libs/org.a myfoss-os-vendor-libs-org.a-1.2-"* ]]
}

@test "two checkouts whose get.sh is the same name the same volume" {
  volumes vendor/libs/org.a
  first="${output}"
  mkdir -p "${work}/other/vendor/libs/org.a"
  cp "${work}/vendor/libs/org.a/get.sh" "${work}/other/vendor/libs/org.a/get.sh"
  cd "${work}/other" || return
  run "${script}" vendor/libs/org.a
  [[ "${output}" == "${first}" ]]
}

@test "--prefix prints the start of every vendor volume's name" {
  run "${script}" --prefix
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "myfoss-os-vendor-" ]]
}

@test "a get.sh with no VERSION line fails and names the package" {
  printf '#!/bin/sh\nURL=x\n' >"${work}/vendor/libs/org.a/get.sh"
  volumes vendor/libs/org.a
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "vendor-volumes: no VERSION= line in vendor/libs/org.a/get.sh" ]]
}

@test "a package dir with no get.sh fails and names it" {
  volumes vendor/libs/nothing
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "vendor-volumes: no get.sh in vendor/libs/nothing" ]]
}

@test "no argument prints the usage and exits 2" {
  run "${script}"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: vendor-volumes.sh <package dir>... | --prefix" ]]
}
