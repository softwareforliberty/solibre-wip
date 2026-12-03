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

@test "the compile step mounts every vendor folder read-only" {
  run compile_line

  [[ "${output}" == *'dst=/os/vendor/'*'/src,volume-subpath=vendor/'*',readonly '* ]]
  [[ "${output}" != *'/src '* ]]
  [[ "${output}" != *'/src,volume-subpath=vendor/'*'/src:rw'* ]]
  # Each source mount's option list ends in readonly.
  mounts="$(grep -oE 'dst=/os/vendor/[^ ]*' <<<"${output}")"
  [[ "$(wc -l <<<"${mounts}")" -gt 20 ]]
  [[ "$(grep -vc ',readonly$' <<<"${mounts}")" -eq 0 ]]
}
