# Covers: console-shell Q1; parallel-checkouts R24
#
# The build runs one make in the container with a job slot for each core, or
# for each of JOBS when it is set, and the sub-makes of the kernel and the
# components share its slots, so no sub-make asks for more of its own.

# shellcheck disable=SC2016 # The patterns hold the container's $(nproc).

# Covers: parallel-checkouts R24
@test "the container's make is given a job slot for each core without JOBS" {
  run env -u JOBS make -n build

  [[ "${output}" == *'step make -- sh -c '\''exec make -C /os -j"$(nproc)" _compile'\'* ]]
}

# Covers: parallel-checkouts R24
@test "an empty JOBS gives a job slot for each core too" {
  run env JOBS= make -n build

  [[ "${output}" == *'make -C /os -j"$(nproc)" _compile'* ]]
}

# Covers: parallel-checkouts R24
@test "JOBS on the command line sets the container's job slots" {
  run env -u JOBS make -n build JOBS=4

  [[ "${output}" == *'make -C /os -j4 _compile'* ]]
  [[ "${output}" != *nproc* ]]
}

# Covers: parallel-checkouts R24
@test "JOBS in the environment sets the container's job slots" {
  run env JOBS=3 make -n build

  [[ "${output}" == *'make -C /os -j3 _compile'* ]]
}

@test "no sub-make asks for a job count of its own" {
  run bash -c "grep -nE -e ' -j[\$0-9]' Makefile | grep -vF 'exec make -C /os -j'"

  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain Q1; parallel-checkouts R25
@test "the gate builds and runs the tests with a job count that is an argument" {
  run grep -F -e 'make "${1:--j$(nproc)}" _test ' scripts/check

  [[ "${status}" -eq 0 ]]
}
