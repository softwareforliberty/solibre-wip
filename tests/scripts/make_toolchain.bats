# Covers: gui-toolchain R1, R2, R40, R46
# shellcheck disable=SC2016 # The expressions in single quotes are make's.
#
# The compile flags our C++ takes and the link flags of a library bundle, as
# the Makefile builds them, read without building anything.

setup() {
  work="$(mktemp -d)"
  cp -R Makefile tools config src "${work}/"
}

teardown() {
  rm -rf "${work}"
}

@test "the C++ language flags turn exceptions and RTTI off" {
  run make -s -C "${work}" _print-cxx-flags

  [[ "${status}" -eq 0 ]]
  [[ " ${output} " == *" -std=c++23 "* ]]
  [[ " ${output} " == *" -fno-exceptions "* ]]
  [[ " ${output} " == *" -fno-rtti "* ]]
}

@test "the C++ warnings are every one the spec names, as errors" {
  run make -s -C "${work}" _print-cxx-flags

  for flag in -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wold-style-cast \
    -Wnon-virtual-dtor -Woverloaded-virtual -Wdocumentation \
    -Wunused-member-function -Wunused-template -Werror; do
    [[ " ${output} " == *" ${flag} "* ]]
  done
}

@test "runpath_flags names a library bundle's folder and its build folder" {
  printf '_runpath:\n\t@echo $(call runpath_flags,org.libc.musl)\n' \
    >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _runpath

  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ ^-Wl,-rpath,/[^[:space:]]*/org\.libc\.musl/1\ -Wl,-rpath-link,${work}/build/obj/bundles/org\.libc\.musl$ ]]
}
