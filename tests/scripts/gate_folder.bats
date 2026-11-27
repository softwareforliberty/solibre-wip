# Covers: gate-speed R10, test-scaffolding R30

setup() {
  work="$(mktemp -d)"
  mkdir "${work}/one"
  folder="${PWD}/scripts/gate-folder.sh"
  id="${PWD}/scripts/checkout-id.sh"
}

teardown() {
  rm -rf "${work}"
}

@test "a linked worktree's folder is named the same in every one" {
  cd "${work}/one"

  [[ "$(sh "${folder}" -linked-0a1b2c)" == build/obj/tests/gate ]]
  [[ "$(sh "${folder}" -other-ffffff)" == build/obj/tests/gate ]]
}

@test "the main checkout's folder carries its id" {
  cd "${work}/one"

  [[ "$(sh "${folder}" '')" == "build/obj/tests/gate-$(sh "${id}")" ]]
}

@test "the folder is the same on every run in a checkout" {
  cd "${work}/one"
  first="$(sh "${folder}" '')"

  [[ "$(sh "${folder}" '')" == "${first}" ]]
}

@test "no suffix, or two, is a usage error" {
  run sh "${folder}"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: gate-folder.sh <suffix>" ]]

  run sh "${folder}" a b
  [[ "${status}" -eq 2 ]]
}
