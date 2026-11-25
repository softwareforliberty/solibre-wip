# Covers: gate-speed R15
#
# container_name, which scripts/container-name.sh gives the scripts that
# start containers: myfoss-os-<tool>-<purpose>-<detail>-p<pid><suffix>.

setup() {
  # shellcheck source=scripts/container-name.sh
  source "${BATS_TEST_DIRNAME}/../../scripts/container-name.sh"
}

@test "the name says the tool, the purpose and the detail, then the pid and the suffix" {
  run container_name check 'shell tests' smoke_test-2of3 4821 -gate-speed-c7dfc9
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "myfoss-os-check-shell-tests-smoke_test-2of3-p4821-gate-speed-c7dfc9" ]]
}

@test "a part that is empty is left out" {
  run container_name test-one '' '' 77 ''
  [[ "${output}" == "myfoss-os-test-one-p77" ]]
  run container_name audit 'c mutation tests' '' 77 -abc123
  [[ "${output}" == "myfoss-os-audit-c-mutation-tests-p77-abc123" ]]
}

@test "each part is lower case, with any other run of characters as one dash and + as p" {
  run container_name audit 'C++ edges' 'udev-core/test_input id' 9 ''
  [[ "${output}" == "myfoss-os-audit-cpp-edges-udev-core-test_input-id-p9" ]]
  run container_name check '  vendor sources: pristine! ' 'a..b' 9 ''
  [[ "${output}" == "myfoss-os-check-vendor-sources-pristine-a..b-p9" ]]
}

@test "the pruner tells a worktree's container by its suffix, and leaves a main checkout's alone" {
  local suffixed='^myfoss-os-.*-[0-9a-f]{6}$'
  run container_name check 'shell tests' a-1of1 123456 -gate-speed-c7dfc9
  [[ "${output}" =~ ${suffixed} && "${output}" == *-gate-speed-c7dfc9 ]]
  # A pid of six digits would read as a suffix without its p.
  run container_name check 'shell tests' a-1of1 123456 ''
  [[ ! "${output}" =~ ${suffixed} ]]
}
