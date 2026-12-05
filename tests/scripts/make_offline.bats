# Covers: gui-toolchain R9; two-instances R5, R11, R24
#
# The compile step is a `make` step of the checkout's instance, whose container
# has no network (R2) and whose steps see the vendor folders read-only (R11), so
# no build step downloads anything or writes a vendor source. The recipe names
# neither: the step's kind does.

# The recipe line of the compile step.
compile_line() {
  make -n build | grep -F -e '_compile'
}

@test "the compile step is a make step, which has no network, and the recipe gives it none" {
  run compile_line

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 'scripts/instance step make -- '* ]]
  [[ "${output}" != *network* ]]
  [[ "${output}" != *docker* ]]
}

@test "the compile step's recipe mounts no vendor folder, which a make step sees read-only" {
  run compile_line

  [[ "${output}" != *--mount* ]]
  [[ "${output}" != *volume-subpath* ]]
  [[ "${output}" != *'/src'* ]]
}
