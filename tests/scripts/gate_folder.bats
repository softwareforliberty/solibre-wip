# Covers: gate-speed R10; two-instances R44

setup() {
  work="$(mktemp -d)"
  mkdir "${work}/one" "${work}/two"
  folder="${PWD}/scripts/gate-folder.sh"
}

teardown() {
  rm -rf "${work}"
}

@test "a linked worktree's folder is named the same in every one" {
  cd "${work}/one"

  [[ "$(sh "${folder}" -linked-0a1b2c)" == build/obj/tests/gate ]]
  [[ "$(sh "${folder}" -other-ffffff)" == build/obj/tests/gate ]]
}

@test "the main checkout's folder is the same too: it carries no id" {
  cd "${work}/one"

  [[ "$(sh "${folder}" '')" == build/obj/tests/gate ]]
  [[ "$(cd "${work}/two" && sh "${folder}" '')" == build/obj/tests/gate ]]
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

# Covers: two-instances R44
@test "no script names the checkout's id any more: checkout-id.sh is gone" {
  [[ ! -e "${PWD}/scripts/checkout-id.sh" ]]
  [[ ! -e "${PWD}/tests/scripts/checkout_id.bats" ]]
}
