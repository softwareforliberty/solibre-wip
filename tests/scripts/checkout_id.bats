# Covers: test-scaffolding R30

setup() {
  work="$(mktemp -d)"
  mkdir "${work}/one" "${work}/two"
  id="${PWD}/scripts/checkout-id.sh"
}

teardown() {
  rm -rf "${work}"
}

@test "the id is the same on every run in a folder" {
  cd "${work}/one"
  first="$("${id}")"

  [[ "${first}" =~ ^[0-9]+$ ]]
  [[ "$("${id}")" == "${first}" ]]
}

@test "two checkouts get different ids" {
  one="$(cd "${work}/one" && "${id}")"
  two="$(cd "${work}/two" && "${id}")"

  [[ "${one}" != "${two}" ]]
}

@test "a link to a checkout names the same id as the checkout" {
  ln -s "${work}/one" "${work}/link"

  [[ "$(cd "${work}/link" && "${id}")" == "$(cd "${work}/one" && "${id}")" ]]
}
