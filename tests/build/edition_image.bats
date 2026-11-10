# Covers: filesystem-hierarchy R14, console-shell R12, R17, R18, R19, R39
#
# Needs `make build` first. Run in the build container with the repository
# at /os, the volume of intermediate files at /os/build/obj and the vendor
# volumes mounted read-only.

image=build/obj/editions/dev.img
musl=libraries/org.libc.musl/1
bash=commands/org.gnu.bash

setup() {
  work="$(mktemp -d)"
}

teardown() {
  rm -rf "${work}"
}

extract() {
  fsck.erofs --extract="${work}/tree" "${image}" >/dev/null
  tree="${work}/tree"
}

# The listing the image must have, one "path type mode" per line.
expected_listing() {
  printf '%s\n' \
    'commands d 755' \
    'commands/org.gnu.bash d 755' \
    'commands/org.gnu.bash/COPYING f 644' \
    'commands/org.gnu.bash/bash f 755' \
    'commands/org.gnu.bash/manifest.kdl f 644' \
    'commands/org.gnu.bash/profile f 644' \
    'commands/org.gnu.bash/termcap f 644' \
    'commands/org.solibre.init d 755' \
    'commands/org.solibre.init/init f 755' \
    'commands/org.solibre.init/manifest.kdl f 644' \
    'libraries d 755' \
    'libraries/org.libc.musl d 755' \
    'libraries/org.libc.musl/1 d 755' \
    'libraries/org.libc.musl/1/COPYRIGHT f 644' \
    'libraries/org.libc.musl/1/ld-musl-x86_64.so.1 l 777' \
    'libraries/org.libc.musl/1/libc.so f 755' \
    'libraries/org.libc.musl/1/manifest.kdl f 644' | LC_ALL=C sort
}

@test "the image holds exactly the listed entries, with their types and modes" {
  extract

  run bash -c "cd '${tree}' && find . -mindepth 1 -printf '%P %y %m\n' | LC_ALL=C sort"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "$(expected_listing)" ]]
}

@test "every entry is owned by uid and gid 0" {
  extract

  run bash -c "cd '${tree}' && find . -mindepth 1 \( ! -user 0 -o ! -group 0 \)"

  [[ -z "${output}" ]]
}

@test "init is a static x86_64 executable" {
  extract

  run file "${tree}/commands/org.solibre.init/init"

  [[ "${output}" == *"ELF 64-bit LSB executable, x86-64"* ]]
  [[ "${output}" == *"statically linked"* ]]
}

@test "bash names the loader, needs only libc.so and has no RPATH (R12)" {
  extract

  run readelf -lWd "${tree}/${bash}/bash"

  [[ "${output}" == *"Requesting program interpreter: /system/current/libraries/org.libc.musl/1/ld-musl-x86_64.so.1"* ]]
  [[ "$(grep -c '(NEEDED)' <<<"${output}")" -eq 1 ]]
  [[ "${output}" == *"Shared library: [libc.so]"* ]]
  [[ "${output}" != *"RPATH"* && "${output}" != *"RUNPATH"* ]]
}

@test "libc.so is an x86-64 shared object and the loader links to it (R12, R17)" {
  extract

  run file "${tree}/${musl}/libc.so"
  [[ "${output}" == *"ELF 64-bit LSB shared object, x86-64"* ]]
  [[ "$(readlink "${tree}/${musl}/ld-musl-x86_64.so.1")" == libc.so ]]
}

@test "each licence file is a copy of the source's (R18)" {
  extract

  cmp "${tree}/${musl}/COPYRIGHT" vendor/libraries/org.libc.musl/src/COPYRIGHT
  cmp "${tree}/${bash}/COPYING" vendor/commands/org.gnu.bash/src/COPYING
}

@test "each manifest is identical to its source (R19)" {
  extract

  cmp "${tree}/${musl}/manifest.kdl" src/org.libc.musl/manifest.kdl
  cmp "${tree}/${bash}/manifest.kdl" src/org.gnu.bash/manifest.kdl
  cmp "${tree}/commands/org.solibre.init/manifest.kdl" \
    src/org.solibre.init/manifest.kdl
}

@test "the profile and the termcap file are copies of the sources (R21)" {
  extract

  cmp "${tree}/${bash}/profile" src/org.gnu.bash/profile
  cmp "${tree}/${bash}/termcap" src/org.gnu.bash/termcap
}

@test "the image is LZ4 compressed" {
  run dump.erofs -S "${image}"
  [[ "${output}" =~ compressed\ files:\ +[1-9] ]]

  run dump.erofs -s "${image}"
  [[ "${output}" == *"lz4_max_distance"* ]]
}

@test "the image has the zero UUID and timestamp" {
  run dump.erofs -s "${image}"

  [[ "${output}" == *"UUID:"*"00000000-0000-0000-0000-000000000000"* ]]
  [[ "${output}" == *"created:"*"1970"* ]]
}
