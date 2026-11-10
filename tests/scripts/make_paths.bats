# Covers: filesystem-hierarchy R6, R7

setup() {
  work="$(mktemp -d)"
  cp -R Makefile tools config "${work}/"
  outputs=(build/obj/include/solibre/paths.h build/obj/paths.mk)
}

teardown() {
  rm -rf "${work}"
}

break_paths_file() {
  printf 'dir "etc" id="etc"\n' >"${work}/config/paths.kdl"
  touch -t 203001010000 "${work}/config/paths.kdl"
}

@test "the paths rule writes both outputs from a good tree" {
  run make -C "${work}" _paths

  [[ "${status}" -eq 0 ]]
  [[ -s "${work}/${outputs[0]}" ]]
  [[ -s "${work}/${outputs[1]}" ]]
}

@test "a broken paths file fails the build with the message" {
  break_paths_file

  run make -C "${work}" _paths

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"config/paths.kdl: /etc: legacy directory not allowed"* ]]
  [[ ! -e "${work}/${outputs[0]}" ]]
  [[ ! -e "${work}/${outputs[1]}" ]]
}

@test "a broken paths file leaves both existing outputs unchanged" {
  make -C "${work}" _paths
  header="$(cat "${work}/${outputs[0]}")"
  fragment="$(cat "${work}/${outputs[1]}")"
  break_paths_file

  run make -C "${work}" _paths

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"config/paths.kdl: /etc: legacy directory not allowed"* ]]
  [[ "$(cat "${work}/${outputs[0]}")" == "${header}" ]]
  [[ "$(cat "${work}/${outputs[1]}")" == "${fragment}" ]]
}

@test "a missing output is regenerated" {
  make -C "${work}" _paths
  rm "${work}/${outputs[1]}"

  run make -C "${work}" _paths

  [[ "${status}" -eq 0 ]]
  [[ -s "${work}/${outputs[1]}" ]]
}

# Covers: filesystem-hierarchy R20
@test "every init object depends on the build-wide constants" {
  make -C "${work}" _paths

  run make -C "${work}" --dry-run --print-data-base _paths

  grep -qE '^build/obj/init/%\.o: .*build/obj/init-flags' <<<"${output}"
}

# Covers: filesystem-hierarchy R6
@test "the init object rule writes a phony target for each header" {
  run grep -c -e '-MMD -MP' Makefile
  [[ "${output}" -eq 1 ]]
}
