# Covers: console-shell Q1
#
# The build runs one make in the container with a job slot for each core, and
# the sub-makes of the kernel and the components share its slots, so no
# sub-make asks for more of its own.

# shellcheck disable=SC2016 # The patterns hold the container's $(nproc).

@test "the container's make is given a job slot for each core" {
  run make -n build

  [[ "${output}" == *'make -C /os -j"$(nproc)" _compile'* ]]
}

@test "no sub-make asks for a job count of its own" {
  run grep -nE -e ' -j[$0-9]' Makefile

  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain Q1
@test "the gate builds and runs the tests with a job slot for each core" {
  run grep -F -e 'make -j "$(nproc)" _test ' scripts/check

  [[ "${status}" -eq 0 ]]
}
