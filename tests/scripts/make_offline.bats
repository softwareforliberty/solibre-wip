# Covers: gui-toolchain R9
#
# The compile step runs with no network, and the vendor sources are mounted
# read-only, so no build step downloads anything or writes a vendor source.

# The docker run line of the compile step.
compile_line() {
  make -n build | grep -F -e '_compile'
}

@test "the compile step's container has no network" {
  run compile_line

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'docker run --rm --network none '* ]]
}

@test "the compile step mounts every vendor source read-only" {
  run compile_line

  [[ "${output}" == *'/src:ro'* ]]
  [[ "${output}" != *'/src '* ]]
  [[ "${output}" != *'/src:rw'* ]]
}
