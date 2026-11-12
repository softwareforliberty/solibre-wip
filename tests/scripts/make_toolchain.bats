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

# Covers: gui-toolchain R14, R35
@test "the Makefile names no library file: the fragments do" {
  run grep -nE 'lib[A-Za-z0-9+_-]+\.so\.[0-9]' "${work}/Makefile"

  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain R6, R14, R35
@test "a library's bundle variables are derived from its fragment" {
  printf '_bundle:\n\t@echo $(org.freetype_ABI_MAJOR) $(org.freetype_PREFIX) $(org.freetype_DIGEST)\n\t@echo $(org.freetype_FILES)\n' \
    >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _bundle

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "6 ${work}/build/obj/freetype/prefix build/obj/digests/freetype" ]]
  [[ "${lines[1]}" == "libfreetype.so.6:0755 LICENSE.TXT:0644 FTL.TXT:0644 manifest.kdl:0644" ]]
}

# Covers: gui-toolchain R14, R35
@test "a library with a folder outside its prefix is read from the staged tree, the others from their prefix" {
  printf '_built:\n\t@echo $(FREETYPE_BUILT)\n\t@echo $(LIBINPUT_BUILT)\n\t@echo $(LIBINPUT_LIBDIR)\n' \
    >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _built

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "${work}/build/obj/freetype/prefix/lib/libfreetype.so.6" ]]
  [[ "${lines[1]}" == "${work}/build/obj/libinput/stage/system/current/libraries/org.freedesktop.libinput/10/libinput.so.10" ]]
  [[ "${lines[2]}" == /system/current/libraries/org.freedesktop.libinput/10 ]]
}

# Covers: gui-toolchain R35
@test "libc++'s files are derived the same way, its licence included" {
  printf '_bundle:\n\t@echo $(org.llvm.libcxx_FILES)\n' >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _bundle

  [[ "${output}" == "libc++.so.1:0755 LICENSE.TXT:0644 manifest.kdl:0644" ]]
}

# Covers: gui-toolchain R12
@test "machine_settings_bundle turns the hierarchy's format into a bundle's folder" {
  printf '_machine:\n\t@echo $(call machine_settings_bundle,org.xkbcommon)\n' \
    >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _machine

  [[ "${output}" == /library/settings/machine/org.xkbcommon ]]
}
