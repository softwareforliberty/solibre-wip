# Covers: shared-tidy-cache R2, R3, R5, R6
#
# The shared clang-tidy cache's owner lists, run against a scratch cache: a
# full lint's running list becomes its owner's list, and dropping an owner
# deletes the keys and records no other list, or running lint, holds.

bats_require_minimum_version 1.5.0

setup() {
  cache="${BATS_TEST_TMPDIR}/cache"
  mkdir -p "${cache}/owners" "${cache}/files"
  export TIDY_CACHE="${cache}"
  owners="scripts/tidy-cache-owners.sh"
}

# Makes a key, and a record of a clean source that names it.
key() {
  : >"${cache}/$1"
  printf '%s\nsize time path\n' "$1" >"${cache}/files/record-$1"
}

@test "a full lint's running list becomes its owner's list, sorted, once each" {
  printf '%s\n' k2 k1 k2 >"${cache}/owners/a.run"

  run sh "${owners}" record a

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${cache}/owners/a")" == $'k1\nk2' ]]
  [[ ! -e "${cache}/owners/a.run" ]]
}

@test "a full lint that found nothing clean leaves its owner an empty list" {
  printf 'old\n' >"${cache}/owners/a"

  run sh "${owners}" record a

  [[ "${status}" -eq 0 ]]
  [[ ! -s "${cache}/owners/a" ]]
}

@test "dropping an owner deletes the keys and records only it held" {
  key k1
  key k2
  key k3
  key k4
  printf '%s\n' k1 k2 >"${cache}/owners/a"
  printf '%s\n' k2 k3 >"${cache}/owners/b"
  # A full lint still running holds k4.
  printf 'k4\n' >"${cache}/owners/c.run"

  run sh "${owners}" drop a

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 'tidy-cache owner a' ]]
  [[ ! -e "${cache}/owners/a" && ! -e "${cache}/k1" ]]
  [[ ! -e "${cache}/files/record-k1" ]]
  [[ -e "${cache}/k2" && -e "${cache}/k3" && -e "${cache}/k4" ]]
  [[ -e "${cache}/files/record-k2" && -e "${cache}/files/record-k4" ]]
}

@test "dropping an owner with no list changes nothing and prints nothing" {
  key k1

  run sh "${owners}" drop gone

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ -e "${cache}/k1" ]]
}

@test "keeping some owners drops every other list, but no running one" {
  key k1
  key k2
  printf 'k1\n' >"${cache}/owners/main"
  printf 'k2\n' >"${cache}/owners/gone-abc123"
  printf 'k2\n' >"${cache}/owners/live-def456.run"

  run sh "${owners}" keep main live-def456

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 'tidy-cache owner gone-abc123' ]]
  [[ -e "${cache}/owners/main" && -e "${cache}/owners/live-def456.run" ]]
  [[ ! -e "${cache}/owners/gone-abc123" ]]
  [[ -e "${cache}/k1" && -e "${cache}/k2" ]]
}

@test "with DRY_RUN it prints the owners it would drop and changes nothing" {
  key k1
  printf 'k1\n' >"${cache}/owners/gone-abc123"

  DRY_RUN=1 run sh "${owners}" keep main

  [[ "${output}" == 'tidy-cache owner gone-abc123' ]]
  [[ -e "${cache}/owners/gone-abc123" && -e "${cache}/k1" ]]
}

@test "a key left by no owner at all, as before the lists, goes with the next drop" {
  key k1
  key orphan
  printf 'k1\n' >"${cache}/owners/main"
  printf 'k1\n' >"${cache}/owners/gone-abc123"

  run sh "${owners}" drop gone-abc123

  [[ -e "${cache}/k1" && ! -e "${cache}/orphan" ]]
}

@test "a wrong use prints the usage and fails" {
  run sh "${owners}" sweep

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == 'usage: tidy-cache-owners.sh record <owner> | drop <owner>... | keep <owner>...' ]]
}
