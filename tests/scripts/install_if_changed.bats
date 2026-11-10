# Covers: filesystem-hierarchy R20

setup() {
  work="$(mktemp -d)"
  printf 'content' >"${work}/src"
}

teardown() {
  rm -rf "${work}"
}

@test "installs the source when the destination is missing" {
  run "${TEST_SHELL:-sh}" scripts/install-if-changed.sh \
    "${work}/src" "${work}/dst"

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${work}/dst")" == content ]]
}

@test "leaves a destination with the same content untouched" {
  printf 'content' >"${work}/dst"
  touch -t 200001010000 "${work}/dst"
  touch "${work}/marker"

  run "${TEST_SHELL:-sh}" scripts/install-if-changed.sh \
    "${work}/src" "${work}/dst"

  [[ "${status}" -eq 0 ]]
  [[ "${work}/marker" -nt "${work}/dst" ]]
}

@test "replaces a destination with different content" {
  printf 'old' >"${work}/dst"

  run "${TEST_SHELL:-sh}" scripts/install-if-changed.sh \
    "${work}/src" "${work}/dst"

  [[ "$(cat "${work}/dst")" == content ]]
}

@test "leaves no temporary file behind" {
  run "${TEST_SHELL:-sh}" scripts/install-if-changed.sh \
    "${work}/src" "${work}/dst"

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/dst.tmp" ]]
}

@test "removes its temporary file when the copy fails" {
  # The destination is a folder that already holds a folder of the same name
  # as the temporary file, so the final move fails.
  mkdir -p "${work}/dst/dst.tmp"

  run "${TEST_SHELL:-sh}" scripts/install-if-changed.sh \
    "${work}/src" "${work}/dst"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"dst"* ]]
  [[ ! -e "${work}/dst.tmp" ]]
}

@test "fails when the source is missing" {
  run "${TEST_SHELL:-sh}" scripts/install-if-changed.sh \
    "${work}/absent" "${work}/dst"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"absent"* ]]
  [[ ! -e "${work}/dst" ]]
}
