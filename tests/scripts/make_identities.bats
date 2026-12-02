# Covers: process-identities R2, R3
# shellcheck disable=SC2016 # The expressions in single quotes are make's.

setup() {
  work="$(mktemp -d)"
  mkdir "${work}/scripts"
  cp scripts/install-if-changed.sh scripts/cleanup.sh "${work}/scripts/"
  cp -R Makefile tools config src "${work}/"
  header=build/obj/include/solibre/identities.h
}

teardown() {
  rm -rf "${work}"
}

@test "the real file gives a header that compiles under -std=c99 -Wall -Wextra -Werror" {
  run make -C "${work}" _headers
  [[ "${status}" -eq 0 ]]

  printf '#include <solibre/identities.h>\n#include <solibre/identities.h>\nint main(void) { return SOLIBRE_IDENTITY_DISPLAY_UID + SOLIBRE_IDENTITY_APP_GID; }\n' \
    >"${work}/probe.c"
  run gcc -std=c99 -Wall -Wextra -Werror -I"${work}/build/obj/include" \
    -o "${work}/probe" "${work}/probe.c"
  [[ "${status}" -eq 0 ]]
  [[ "$(head -n 1 "${work}/${header}")" == '/* Generated from config/identities.kdl. Do not edit. */' ]]
}

@test "a broken file fails the build with its line and leaves the header as it was" {
  make -C "${work}" _headers
  before="$(cat "${work}/${header}")"
  printf 'identity "a" uid=5 gid=5\n' >"${work}/config/identities.kdl"
  touch -t 203001010000 "${work}/config/identities.kdl"

  run make -C "${work}" _headers

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"config/identities.kdl: a: uid out of range"* ]]
  [[ "$(cat "${work}/${header}")" == "${before}" ]]
}

@test "a broken file stops the build before any header exists" {
  printf 'identity "a" uid=100\n' >"${work}/config/identities.kdl"

  run make -C "${work}" _headers

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"config/identities.kdl: a: missing gid"* ]]
  [[ ! -e "${work}/${header}" ]]
}

@test "a comment edit regenerates the header but keeps its time" {
  make -C "${work}" _headers
  touch -d 2000-01-01 "${work}/${header}"
  printf '// a comment\n' >>"${work}/config/identities.kdl"
  touch -t 203001010000 "${work}/config/identities.kdl"

  run make -C "${work}" _headers

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-m tools.identgen"* ]]
  [[ "$(stat -c %Y "${work}/${header}")" == "$(date -d 2000-01-01 +%s)" ]]
}

@test "a changed uid replaces the header" {
  make -C "${work}" _headers
  sed -i 's/uid=102 gid=102/uid=106 gid=102/' "${work}/config/identities.kdl"
  touch -t 203001010000 "${work}/config/identities.kdl"

  run make -C "${work}" _headers

  [[ "${status}" -eq 0 ]]
  grep -qx '#define SOLIBRE_IDENTITY_APP_UID 106' "${work}/${header}"
}

@test "a deleted header is generated again, and a second run does nothing" {
  make -C "${work}" _headers
  rm "${work}/${header}"

  run make -C "${work}" _headers
  [[ "${status}" -eq 0 ]]
  [[ -s "${work}/${header}" ]]

  run make -C "${work}" _headers
  [[ "${output}" != *"-m tools.identgen"* ]]
}
