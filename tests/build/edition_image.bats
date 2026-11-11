# Covers: process-identities R17, R21, R23; filesystem-hierarchy R14, console-shell R12, R17, R18, R19, R20, R39
#
# Needs `make build` first. Run in the build container with the repository
# at /os, the volume of intermediate files at /os/build/obj and the vendor
# volumes mounted read-only.

# shellcheck source=tests/build/disabled_applets.bash
source tests/build/disabled_applets.bash

image=build/obj/editions/dev.img
musl=libraries/org.libc.musl/1
bash=commands/org.gnu.bash
toybox=commands/net.landley.toybox

setup() {
  work="$(mktemp -d)"
}

teardown() {
  rm -rf "${work}" /system/current
  rmdir /system 2>/dev/null || true
}

extract() {
  fsck.erofs --extract="${work}/tree" "${image}" >/dev/null
  tree="${work}/tree"
}

# The listing the image must have, one "path type mode" per line.
expected_listing() {
  printf '%s\n' \
    'commands d 755' \
    'commands/net.landley.toybox d 755' \
    'commands/net.landley.toybox/LICENSE f 644' \
    'commands/net.landley.toybox/manifest.kdl f 644' \
    'commands/net.landley.toybox/toybox f 755' \
    'commands/org.gnu.bash d 755' \
    'commands/org.gnu.bash/COPYING f 644' \
    'commands/org.gnu.bash/bash f 755' \
    'commands/org.gnu.bash/manifest.kdl f 644' \
    'commands/org.gnu.bash/profile f 644' \
    'commands/org.gnu.bash/termcap f 644' \
    'commands/org.solibre.init d 755' \
    'commands/org.solibre.init/init f 755' \
    'commands/org.solibre.init/manifest.kdl f 644' \
    'commands/org.solibre.sandbox d 755' \
    'commands/org.solibre.sandbox/manifest.kdl f 644' \
    'commands/org.solibre.sandbox/sandbox-check f 755' \
    'libraries d 755' \
    'libraries/org.libc.musl d 755' \
    'libraries/org.libc.musl/1 d 755' \
    'libraries/org.libc.musl/1/COPYRIGHT f 644' \
    'libraries/org.libc.musl/1/ld-musl-x86_64.so.1 l 777' \
    'libraries/org.libc.musl/1/libc.so f 755' \
    'libraries/org.libc.musl/1/manifest.kdl f 644'
  while read -r applet; do
    printf 'commands/net.landley.toybox/%s l 777\n' "${applet}"
  done <build/obj/toybox-applets
}

@test "the image holds exactly the listed entries, with their types and modes" {
  extract

  run bash -c "cd '${tree}' && find . -mindepth 1 -printf '%P %y %m\n' | LC_ALL=C sort"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "$(expected_listing | LC_ALL=C sort)" ]]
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

# Covers: process-identities R17
@test "sandbox-check is a static x86_64 executable with no interpreter and no NEEDED entry" {
  extract
  local program="${tree}/commands/org.solibre.sandbox/sandbox-check"

  run file "${program}"
  [[ "${output}" == *"ELF 64-bit LSB executable, x86-64"* ]]
  [[ "${output}" == *"statically linked"* ]]

  run readelf -lWd "${program}"
  [[ "${output}" != *"Requesting program interpreter"* ]]
  [[ "${output}" != *"(NEEDED)"* ]]
}

# Covers: process-identities R21
@test "the sandbox manifest is one comment, a valid KDL document with no nodes" {
  extract
  local manifest="${tree}/commands/org.solibre.sandbox/manifest.kdl"

  cmp "${manifest}" src/org.solibre.sandbox/manifest.kdl
  [[ "$(grep -c . "${manifest}")" -eq 1 ]]
  [[ "$(head -c 2 "${manifest}")" == "//" ]]
  run /opt/solibre-python/bin/python -c \
    'import sys, ckdl; sys.exit(len(ckdl.parse(open(sys.argv[1]).read(), version=2).nodes))' "${manifest}"
  [[ "${status}" -eq 0 ]]
}

@test "bash and toybox name the loader, need only libc.so and have no RPATH (R12)" {
  extract
  local program

  for program in "${bash}/bash" "${toybox}/toybox"; do
    run readelf -lWd "${tree}/${program}"

    [[ "${output}" == *"Requesting program interpreter: /system/current/libraries/org.libc.musl/1/ld-musl-x86_64.so.1"* ]]
    [[ "$(grep -c '(NEEDED)' <<<"${output}")" -eq 1 ]]
    [[ "${output}" == *"Shared library: [libc.so]"* ]]
    [[ "${output}" != *"RPATH"* && "${output}" != *"RUNPATH"* ]]
  done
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
  cmp "${tree}/${toybox}/LICENSE" vendor/commands/net.landley.toybox/src/LICENSE
}

@test "each manifest is identical to its source (R19)" {
  extract

  cmp "${tree}/${musl}/manifest.kdl" src/org.libc.musl/manifest.kdl
  cmp "${tree}/${bash}/manifest.kdl" src/org.gnu.bash/manifest.kdl
  cmp "${tree}/${toybox}/manifest.kdl" src/net.landley.toybox/manifest.kdl
  cmp "${tree}/commands/org.solibre.init/manifest.kdl" \
    src/org.solibre.init/manifest.kdl
  cmp "${tree}/commands/org.solibre.sandbox/manifest.kdl" \
    src/org.solibre.sandbox/manifest.kdl
}

@test "the profile and the termcap file are copies of the sources (R21)" {
  extract

  cmp "${tree}/${bash}/profile" src/org.gnu.bash/profile
  cmp "${tree}/${bash}/termcap" src/org.gnu.bash/termcap
}

@test "the toybox links are the names toybox prints, each pointing at toybox (R20)" {
  extract
  local printed links applet

  printed="$("${tree}/${musl}/libc.so" "${tree}/${toybox}/toybox" \
    | xargs -n1 | grep -vx toybox | LC_ALL=C sort)"
  links="$(cd "${tree}/${toybox}" && find . -type l -printf '%P\n' | LC_ALL=C sort)"

  [[ -n "${printed}" ]]
  [[ "${printed}" == "${links}" ]]
  for applet in ${links}; do
    [[ "$(readlink "${tree}/${toybox}/${applet}")" == toybox ]]
  done
}

@test "no disabled applet is linked, and toybox holds nothing but its own files (R20, R24)" {
  extract
  local applet

  for applet in $(disabled_applets); do
    [[ ! -e "${tree}/${toybox}/${applet}" ]]
  done
  run find "${tree}/${toybox}" -type f -printf '%f\n'
  [[ "$(LC_ALL=C sort <<<"${output}")" == $'LICENSE\nmanifest.kdl\ntoybox' ]]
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

# Covers: console-shell R10, R22
@test "bash carries the build options of the Unix paths table (R10, R22)" {
  extract
  local shell_path="/system/current/${bash}:/system/current/${toybox}"

  # shellcheck disable=SC2016 # The shell expands it.
  run env -i "${tree}/${musl}/libc.so" "${tree}/${bash}/bash" -c 'echo "$PATH"'

  [[ "${output}" == "${shell_path}" ]]
  # The strings the options compile in: the termcap file, the loadable
  # builtins' folder and (through `command -p`, which has no confstr to ask)
  # the standard utilities' path.
  run grep -a -c -F -e "/system/current/${bash}/termcap" \
    "${tree}/${bash}/bash"
  [[ "${output}" -ge 1 ]]
  # shellcheck disable=SC2016 # The shell expands it.
  run env -i "${tree}/${musl}/libc.so" "${tree}/${bash}/bash" -c \
    'echo "$BASH_LOADABLES_PATH"'
  [[ "${output}" == "/system/current/${bash}" ]]
}

# Covers: console-shell R22
@test "command -p searches the toybox folder, not /bin (R22)" {
  extract
  local folder="/system/current/${toybox}"
  mkdir -p "${folder}"
  : >"${folder}/ls"
  chmod 755 "${folder}/ls"

  # The container's /bin/ls would answer if `command -p` used the usual path.
  # shellcheck disable=SC2016 # The shell expands it.
  run env -i "${tree}/${musl}/libc.so" "${tree}/${bash}/bash" -c \
    'PATH=/nowhere; command -pv ls'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "${folder}/ls" ]]
}
