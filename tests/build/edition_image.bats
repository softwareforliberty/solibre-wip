# Covers: process-identities R17, R21, R23; filesystem-hierarchy R14, console-shell R12, R17, R18, R19, R20, R39,
# gui-toolchain R1, R3, R14, R15, R17, R33, R34, R35, R36, R5, R10, R12, R37, R39, R40, R42,
# display-core R47; toolkit-demo R3, R4, R7, R61; desktop R5, R43, R52, R57, R60, R71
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

# The library bundles this task adds, as <bundle>:<ABI major>, with the files of
# each besides its library and manifest: <licence in the bundle>=<source path>.
library_bundles=(
  org.llvm.libcxx:1 org.freetype:6 io.github.harfbuzz:0
  org.freedesktop.libevdev:2 org.bitmath.mtdev:1 org.solibre.udev:1
  org.freedesktop.libinput:10 org.xkbcommon:0
  io.github.adah1972.libunibreak:6 io.github.tehreer.sheenbidi:3
  org.solibre.toolkit:0
)
libinput_src=vendor/libraries/org.freedesktop.libinput/src

# The library file of a bundle.
library_file() {
  case "$1" in
    org.llvm.libcxx) echo libc++.so.1 ;;
    org.freetype) echo libfreetype.so.6 ;;
    io.github.harfbuzz) echo libharfbuzz.so.0 ;;
    org.freedesktop.libevdev) echo libevdev.so.2 ;;
    org.bitmath.mtdev) echo libmtdev.so.1 ;;
    org.solibre.udev) echo libudev.so.1 ;;
    org.freedesktop.libinput) echo libinput.so.10 ;;
    org.xkbcommon) echo libxkbcommon.so.0 ;;
    io.github.adah1972.libunibreak) echo libunibreak.so.6 ;;
    io.github.tehreer.sheenbidi) echo libSheenBidi.so.3 ;;
    org.solibre.toolkit) echo libsolibre-toolkit.so.0 ;;
    *) return 1 ;;
  esac
}

# The licence files of a bundle, as <name in the bundle>=<path in its source>.
library_licences() {
  case "$1" in
    org.llvm.libcxx) echo "LICENSE.TXT=libcxx/LICENSE.TXT" ;;
    org.freetype) echo "LICENSE.TXT=LICENSE.TXT" "FTL.TXT=docs/FTL.TXT" ;;
    org.xkbcommon) echo "LICENSE=LICENSE" ;;
    io.github.adah1972.libunibreak) echo "LICENCE=LICENCE" ;;
    io.github.tehreer.sheenbidi) echo "LICENSE=LICENSE" ;;
    org.solibre.udev | org.solibre.toolkit) ;;
    *) echo "COPYING=COPYING" ;;
  esac
}

# The listing of the library bundles, one "path type mode" per line.
library_listing() {
  local entry bundle abi licence quirk
  printf '%s\n' 'libraries/org.freedesktop.libinput/10/libinput d 755'
  for entry in "${library_bundles[@]}"; do
    bundle="${entry%%:*}"
    abi="${entry##*:}"
    printf 'libraries/%s d 755\nlibraries/%s/%s d 755\n' "${bundle}" "${bundle}" "${abi}"
    printf 'libraries/%s/%s/%s f 755\n' "${bundle}" "${abi}" "$(library_file "${bundle}")"
    printf 'libraries/%s/%s/manifest.kdl f 644\n' "${bundle}" "${abi}"
    for licence in $(library_licences "${bundle}"); do
      printf 'libraries/%s/%s/%s f 644\n' "${bundle}" "${abi}" "${licence%%=*}"
    done
  done
  for quirk in "${libinput_src}"/quirks/*.quirks; do
    printf 'libraries/org.freedesktop.libinput/10/libinput/%s f 644\n' "${quirk##*/}"
  done
}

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

# The font bundles: each is fonts/<bundle>/ with exactly these files and its
# manifest (Font bundles).
font_bundles=(me.rsms.inter io.github.notofonts.noto-sans
  com.google.noto-color-emoji com.jetbrains.mono)

# The files of a font bundle, one per line, as the spec's table lists them.
font_files() {
  case "$1" in
    me.rsms.inter)
      printf '%s\n' InterVariable.ttf InterVariable-Italic.ttf LICENSE.txt
      ;;
    io.github.notofonts.noto-sans)
      printf '%s\n' 'NotoSans[wdth,wght].ttf' 'NotoSans-Italic[wdth,wght].ttf' \
        NotoSans-OFL.txt 'NotoSansArabic[wdth,wght].ttf' NotoSansArabic-OFL.txt \
        'NotoSansHebrew[wdth,wght].ttf' NotoSansHebrew-OFL.txt \
        'NotoSansDevanagari[wdth,wght].ttf' NotoSansDevanagari-OFL.txt \
        'NotoSansThai[wdth,wght].ttf' NotoSansThai-OFL.txt
      ;;
    com.google.noto-color-emoji)
      printf '%s\n' Noto-COLRv1.ttf OFL.txt
      ;;
    com.jetbrains.mono)
      printf '%s\n' 'JetBrainsMono[wght].ttf' 'JetBrainsMono-Italic[wght].ttf' OFL.txt
      ;;
    *) return 1 ;;
  esac
}

# The words of a font bundle's list, <vendor package>:<path in its src/>:<name
# in the bundle>, as its fragment gives them.
font_words() {
  grep -v '^#' "src/$1/build.mk" | grep -Eo '[a-z][a-z.-]*:[^: ]+:[^: ]+'
}

# Where xkeyboard-config installed its data, which the xkb folder must equal.
xkb_installed=build/obj/xkeyboard-config/prefix/share/xkeyboard-config-2
xkb_folder=libraries/org.xkbcommon/0/xkb

# The listing of the fonts and the keymap data, one "path type mode" per line.
data_listing() {
  local bundle name path
  printf '%s\n' 'fonts d 755'
  for bundle in "${font_bundles[@]}"; do
    printf 'fonts/%s d 755\nfonts/%s/manifest.kdl f 644\n' "${bundle}" "${bundle}"
    while read -r name; do
      printf 'fonts/%s/%s f 644\n' "${bundle}" "${name}"
    done < <(font_files "${bundle}")
  done
  printf '%s\n' "${xkb_folder} d 755" "${xkb_folder}/COPYING f 644"
  while read -r path; do
    printf '%s/%s d 755\n' "${xkb_folder}" "${path}"
  done < <(cd "${xkb_installed}" && find -L . -mindepth 1 -type d -printf '%P\n')
  while read -r path; do
    printf '%s/%s f 644\n' "${xkb_folder}" "${path}"
  done < <(cd "${xkb_installed}" && find -L . -type f -printf '%P\n')
}

# Every ELF file this task adds to the image, one path per line: the files of
# the new library bundles, of gui-check's command bundle and of the display's
# bundle that begin with the ELF magic.
new_elf_files() {
  local entry folder file
  local -a folders=("${tree}/commands/org.solibre.gui-check"
    "${tree}/services/org.solibre.display" "${tree}/services/org.solibre.config"
    "${tree}/services/org.solibre.desktop"
    "${tree}/applications/demo.app" "${tree}/applications/files.app"
    "${tree}/applications/text-editor.app")
  for entry in "${library_bundles[@]}"; do
    folders+=("${tree}/libraries/${entry%%:*}")
  done
  for folder in "${folders[@]}"; do
    [[ -d "${folder}" ]] || continue
    while IFS= read -r file; do
      if [[ "$(head -c 4 "${file}" | od -An -tx1 | tr -d ' ')" == 7f454c46 ]]; then
        printf '%s\n' "${file}"
      fi
    done < <(find "${folder}" -type f | LC_ALL=C sort)
  done
}

# The absolute folder of the library bundle that holds a file called $1, or
# nothing when none does.
library_folder_of() {
  local entry bundle abi
  for entry in "${library_bundles[@]}"; do
    bundle="${entry%%:*}"
    abi="${entry##*:}"
    if [[ -e "${tree}/libraries/${bundle}/${abi}/$1" ]]; then
      printf '/system/current/libraries/%s/%s\n' "${bundle}" "${abi}"
    fi
  done
}

# The names `nm -D` shows as defined in a file, one per line, sorted.
exported_names() {
  nm -D --defined-only "$1" | awk '$2 ~ /^[TDBRWVu]$/ { sub(/@.*/, "", $3); print $3 }' | LC_ALL=C sort
}

# The names libudev.map exports, one per line, sorted.
mapped_names() {
  sed -n 's/^[[:space:]]*\(udev_[a-z_]*\);$/\1/p' src/org.solibre.udev/libudev.map | LC_ALL=C sort
}

# The paths under a legacy top folder in a file's strings, one per line, sorted
# and without repeats. The build paths of the .dynstr and the relative __FILE__
# paths R10 allows lie under no such folder, so they are not seen.
legacy_paths_in() {
  strings -a -n 2 "$1" | grep -oP \
    '(?<![A-Za-z0-9_./-])/(usr|etc|bin|sbin|lib|lib64|var|tmp|dev|proc|sys|run|home|root|opt|mnt|srv|boot|media)(?:/[A-Za-z0-9_.%$@+-]+)*/?(?![A-Za-z0-9_.%/-])' \
    | LC_ALL=C sort -u || true
}

# The legacy paths of the Unix paths table that the new files may hold.
unix_paths=(
  /tmp /sys /dev/input/%s /dev/uinput /sys/devices/virtual/input/
  /sys/devices/virtual/dmi/id /sys/firmware/devicetree/base/compatible
  /run/user/%d
)

# The listing the image must have, one "path type mode" per line.
expected_listing() {
  printf '%s\n' \
    'applications d 755' \
    'applications/demo.app d 755' \
    'applications/demo.app/demo f 755' \
    'applications/demo.app/icons d 755' \
    'applications/demo.app/icons/demo-1x.pam f 644' \
    'applications/demo.app/icons/demo-2x.pam f 644' \
    'applications/demo.app/manifest.kdl f 644' \
    'applications/files.app d 755' \
    'applications/files.app/files f 755' \
    'applications/files.app/icons d 755' \
    'applications/files.app/icons/document-1x.pam f 644' \
    'applications/files.app/icons/document-2x.pam f 644' \
    'applications/files.app/icons/files-1x.pam f 644' \
    'applications/files.app/icons/files-2x.pam f 644' \
    'applications/files.app/icons/folder-1x.pam f 644' \
    'applications/files.app/icons/folder-2x.pam f 644' \
    'applications/files.app/manifest.kdl f 644' \
    'applications/text-editor.app d 755' \
    'applications/text-editor.app/icons d 755' \
    'applications/text-editor.app/icons/text-editor-1x.pam f 644' \
    'applications/text-editor.app/icons/text-editor-2x.pam f 644' \
    'applications/text-editor.app/manifest.kdl f 644' \
    'applications/text-editor.app/text-editor f 755' \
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
    'commands/org.solibre.gui-check d 755' \
    'commands/org.solibre.gui-check/gui-check f 755' \
    'commands/org.solibre.gui-check/manifest.kdl f 644' \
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
    'libraries/org.libc.musl/1/manifest.kdl f 644' \
    'services d 755' \
    'services/org.solibre.config d 755' \
    'services/org.solibre.config/config-probe f 755' \
    'services/org.solibre.config/config-server f 755' \
    'services/org.solibre.config/manifest.kdl f 644' \
    'services/org.solibre.desktop d 755' \
    'services/org.solibre.desktop/desktop f 755' \
    'services/org.solibre.desktop/icons d 755' \
    'services/org.solibre.desktop/icons/app-1x.pam f 644' \
    'services/org.solibre.desktop/icons/app-2x.pam f 644' \
    'services/org.solibre.desktop/manifest.kdl f 644' \
    'services/org.solibre.display d 755' \
    'services/org.solibre.display/device-helper f 755' \
    'services/org.solibre.display/display-core f 755' \
    'services/org.solibre.display/display-worker f 755' \
    'services/org.solibre.display/manifest.kdl f 644' \
    'services/org.solibre.display/process-helper f 755' \
    'services/org.solibre.display/test-client f 755' \
    'services/org.solibre.display/themes d 755' \
    'services/org.solibre.display/themes/solibre.kdl f 644'
  while read -r applet; do
    printf 'commands/net.landley.toybox/%s l 777\n' "${applet}"
  done <build/obj/toybox-applets
  library_listing
  data_listing
}

@test "the image holds exactly the listed entries, with their types and modes" {
  extract

  run bash -c "cd '${tree}' && find . -mindepth 1 -printf '%P %y %m\n' | LC_ALL=C sort"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "$(expected_listing | LC_ALL=C sort)" ]]
}

# Covers: gui-toolchain R34
@test "each new library bundle's licence files are byte for byte copies of the source's (R34)" {
  extract
  local entry bundle abi licence dir

  for entry in "${library_bundles[@]}"; do
    bundle="${entry%%:*}"
    abi="${entry##*:}"
    for licence in $(library_licences "${bundle}"); do
      dir="vendor/libraries/${bundle}/src"
      cmp "${tree}/libraries/${bundle}/${abi}/${licence%%=*}" "${dir}/${licence##*=}"
    done
  done
}

# Covers: gui-toolchain R35
@test "each new library bundle's manifest is a copy of its source's (R35)" {
  extract
  local entry bundle abi

  for entry in "${library_bundles[@]}"; do
    bundle="${entry%%:*}"
    abi="${entry##*:}"
    cmp "${tree}/libraries/${bundle}/${abi}/manifest.kdl" "src/${bundle}/manifest.kdl"
  done
}

# Covers: gui-toolchain R35, R36
@test "gui-check's command bundle holds the program and a copy of its manifest (R35, R36)" {
  extract
  local folder="${tree}/commands/org.solibre.gui-check"

  cmp "${folder}/manifest.kdl" src/org.solibre.gui-check/manifest.kdl
  cmp "${folder}/gui-check" build/obj/bundles/org.solibre.gui-check/gui-check
  [[ "$(new_elf_files)" == *"${folder}/gui-check"* ]]
}

# Covers: display-core R47, R50; seat-helper-split R28
@test "the display's bundle holds its programs, a copy of its manifest and a copy of the shipped theme, and no probe (R47)" {
  extract
  local folder="${tree}/services/org.solibre.display"

  cmp "${folder}/manifest.kdl" src/org.solibre.display/manifest.kdl
  cmp "${folder}/themes/solibre.kdl" src/org.solibre.display/themes/solibre.kdl
  cmp "${folder}/display-core" build/obj/bundles/org.solibre.display/display-core
  cmp "${folder}/device-helper" build/obj/bundles/org.solibre.display/device-helper
  cmp "${folder}/process-helper" build/obj/bundles/org.solibre.display/process-helper
  cmp "${folder}/display-worker" build/obj/bundles/org.solibre.display/display-worker
  cmp "${folder}/test-client" build/obj/bundles/org.solibre.display/test-client
  [[ "$(new_elf_files)" == *"${folder}/test-client"* ]]
  [[ "$(new_elf_files)" == *"${folder}/display-worker"* ]]
  [[ "$(new_elf_files)" == *"${folder}/display-core"* ]]
  [[ "$(new_elf_files)" == *"${folder}/device-helper"* ]]
  [[ "$(new_elf_files)" == *"${folder}/process-helper"* ]]
  [[ ! -e "${folder}/seat-helper" ]]
  [[ ! -e "${folder}/display-probe" ]]
}

# Covers: config-server R63
@test "the config bundle holds the server, the probe and a copy of its manifest (R63)" {
  extract
  local folder="${tree}/services/org.solibre.config"

  cmp "${folder}/manifest.kdl" src/org.solibre.config/manifest.kdl
  cmp "${folder}/config-server" build/obj/bundles/org.solibre.config/config-server
  cmp "${folder}/config-probe" build/obj/bundles/org.solibre.config/config-probe
  [[ "$(new_elf_files)" == *"${folder}/config-server"* ]]
  [[ "$(new_elf_files)" == *"${folder}/config-probe"* ]]
}

# Covers: config-server R51, R63
@test "the config server and the probe need the C++ runtime and the C library alone (R51)" {
  extract
  local program needed

  for program in config-server config-probe; do
    run readelf -d "${tree}/services/org.solibre.config/${program}"
    needed="$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)"
    [[ "${needed}" == "libc++.so.1
libc.so" ]]
  done
}

# Covers: toolkit-demo R7
@test "libunibreak and SheenBidi need the C library alone and hold their sonames (R7)" {
  extract
  local entry bundle abi library

  for entry in io.github.adah1972.libunibreak:6:libunibreak.so.6 \
    io.github.tehreer.sheenbidi:3:libSheenBidi.so.3; do
    IFS=: read -r bundle abi library <<<"${entry}"
    run readelf -d "${tree}/libraries/${bundle}/${abi}/${library}"
    [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}")" == "libc.so" ]]
    [[ "${output}" == *"Library soname: [${library}]"* ]]
  done
}

# Covers: gui-toolchain R37
@test "libinput's bundle holds every quirks file of the release, byte for byte (R37)" {
  extract
  local quirk count=0

  for quirk in "${libinput_src}"/quirks/*.quirks; do
    cmp "${tree}/libraries/org.freedesktop.libinput/10/libinput/${quirk##*/}" "${quirk}"
    count=$((count + 1))
  done
  [[ "${count}" -gt 0 ]]
  run find "${tree}/libraries/org.freedesktop.libinput/10/libinput" -type f
  [[ "$(wc -l <<<"${output}")" -eq "${count}" ]]
}

# Covers: gui-toolchain R33
@test "each font bundle holds exactly its listed files, byte for byte, and its manifest (R33)" {
  extract
  local bundle name word package path

  for bundle in "${font_bundles[@]}"; do
    run find "${tree}/fonts/${bundle}" -type f -printf '%f\n'
    [[ "$(LC_ALL=C sort <<<"${output}")" == "$({
      font_files "${bundle}"
      echo manifest.kdl
    } | LC_ALL=C sort)" ]]
    cmp "${tree}/fonts/${bundle}/manifest.kdl" "src/${bundle}/manifest.kdl"
    while read -r word; do
      package="${word%%:*}"
      path="${word#*:}"
      name="${path##*:}"
      path="${path%:*}"
      cmp "${tree}/fonts/${bundle}/${name}" "vendor/fonts/${package}/src/${path}"
    done < <(font_words "${bundle}")
  done
}

# Covers: gui-toolchain R37
@test "the xkb folder equals xkeyboard-config's install with its links followed, plus COPYING, and holds no symlink (R37)" {
  extract
  local folder="${tree}/${xkb_folder}"

  run diff -r "${xkb_installed}" "${folder}" -x COPYING
  [[ "${status}" -eq 0 ]]
  cmp "${folder}/COPYING" vendor/libraries/org.freedesktop.xkeyboard-config/src/COPYING
  run find "${folder}" -type l
  [[ -z "${output}" ]]
}

# Covers: gui-toolchain R1, R40
@test "every new ELF file is x86-64 with no RPATH, and its RUNPATH names exactly the folders its NEEDED entries need (R40)" {
  extract
  local file needed runpath wanted dir found=0

  while IFS= read -r file; do
    found=$((found + 1))
    run readelf -h "${file}"
    [[ "${output}" == *"Machine:"*"Advanced Micro Devices X86-64"* ]]
    run readelf -d "${file}"
    [[ "${output}" != *"(RPATH)"* ]]
    needed="$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}")"
    runpath="$(sed -n 's/.*(RUNPATH).*Library runpath: \[\(.*\)\]/\1/p' <<<"${output}")"
    wanted=""
    while IFS= read -r name; do
      [[ -n "${name}" && "${name}" != libc.so ]] || continue
      dir="$(library_folder_of "${name}")"
      if [[ -z "${dir}" ]]; then
        printf '%s needs %s, which no library bundle holds\n' "${file}" "${name}" >&2
        return 1
      fi
      wanted+="${dir}"$'\n'
    done <<<"${needed}"
    [[ "$(tr ':' '\n' <<<"${runpath}" | grep . | LC_ALL=C sort -u)" == "$(grep . <<<"${wanted}" | LC_ALL=C sort -u)" ]]
    [[ "${needed}" == *libc.so* ]]
  done < <(new_elf_files)
  [[ "${found}" -ge 13 ]]
}

# Covers: gui-toolchain R1, R40
@test "a program this task adds names the loader as its interpreter, and a library has none (R1, R40)" {
  extract
  local file loader="/system/current/libraries/org.libc.musl/1/ld-musl-x86_64.so.1"
  local programs=0

  while IFS= read -r file; do
    run readelf -lW "${file}"
    if [[ "${file}" == */commands/org.solibre.gui-check/gui-check ||
      "${file}" == */services/org.solibre.display/* ||
      "${file}" == */services/org.solibre.config/* ||
      "${file}" == */services/org.solibre.desktop/* ||
      "${file}" == */applications/demo.app/demo ||
      "${file}" == */applications/files.app/files ||
      "${file}" == */applications/text-editor.app/text-editor ]]; then
      programs=$((programs + 1))
      [[ "${output}" == *"Requesting program interpreter: ${loader}]"* ]]
    else
      [[ "${file}" != */commands/* ]]
      [[ "${output}" != *"Requesting program interpreter"* ]]
    fi
  done < <(new_elf_files)
  [[ "${programs}" -eq 12 ]]
}

# Covers: display-core R8, R47; gui-toolchain R40; seat-helper-split R28
@test "each helper needs the C++ runtime and the C library alone, and the core the libraries it links but neither libevdev nor mtdev (R47)" {
  extract
  local folder="${tree}/services/org.solibre.display"

  run readelf -d "${folder}/device-helper"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libc++.so.1
libc.so" ]]

  run readelf -d "${folder}/process-helper"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libc++.so.1
libc.so" ]]

  run readelf -d "${folder}/test-client"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libc++.so.1
libc.so" ]]

  # The worker links the graphics libraries and the two Unicode ones, but
  # none of the input ones.
  run readelf -d "${folder}/display-worker"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libSheenBidi.so.3
libc++.so.1
libc.so
libfreetype.so.6
libharfbuzz.so.0
libunibreak.so.6" ]]

  run readelf -d "${folder}/display-core"
  local needed
  needed="$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)"
  [[ "${needed}" == "libc++.so.1
libc.so
libfreetype.so.6
libharfbuzz.so.0
libinput.so.10
libudev.so.1
libxkbcommon.so.0" ]]
}

# Covers: toolkit-demo R3, R61
@test "the toolkit needs only the C library and the C++ runtime, and exports nothing of detail (R3)" {
  extract
  local library="${tree}/libraries/org.solibre.toolkit/0/libsolibre-toolkit.so.0"

  cmp "${library}" build/obj/bundles/org.solibre.toolkit/libsolibre-toolkit.so.0
  run readelf -d "${library}"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libc++.so.1
libc.so" ]]
  [[ "${output}" == *"Library soname: [libsolibre-toolkit.so.0]"* ]]
  run bash -c "nm -D --defined-only --demangle '${library}' | cut -d' ' -f3-"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"solibre::toolkit::Application::Run()"* ]]
  [[ "${output}" != *"solibre::toolkit::Application::Impl"* ]]
  run grep -Ec '^((vtable|typeinfo|typeinfo name|VTT) for )?solibre::toolkit::detail::' <<<"${output}"
  [[ "${output}" -eq 0 ]]
}

# Covers: toolkit-demo R4, R61
@test "the demo bundle holds the program and a copy of its manifest, one app node naming the program (R4)" {
  extract
  local folder="${tree}/applications/demo.app"

  cmp "${folder}/manifest.kdl" src/org.solibre.demo/manifest.kdl
  cmp "${folder}/demo" build/obj/bundles/org.solibre.demo/demo
  run /opt/solibre-python/bin/python -I -c '
import sys

sys.path.insert(0, ".")
from tools.kdlnodes.parse import parse

nodes = parse(open(sys.argv[1]).read())
assert len(nodes) == 1 and nodes[0].name == "app", nodes
assert nodes[0].props == {"id": "org.solibre.demo", "name": "Toolkit Demo", "entry": "demo", "icon": "demo"}, nodes
' "${folder}/manifest.kdl"
  [[ "${status}" -eq 0 ]]
  [[ -f "${folder}/$(sed -n 's/.*entry="\([^"]*\)".*/\1/p' "${folder}/manifest.kdl")" ]]
  run readelf -d "${folder}/demo"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libc++.so.1
libc.so
libsolibre-toolkit.so.0" ]]
  [[ "$(sed -n 's/.*(RUNPATH).*Library runpath: \[\(.*\)\]/\1/p' <<<"${output}")" == "/system/current/libraries/org.solibre.toolkit/0:/system/current/libraries/org.llvm.libcxx/1" ]]
}

# Covers: desktop R31, R60
@test "the desktop bundle holds the program, a manifest that is a comment only and its icon, linked to the toolkit (R31, R60)" {
  extract
  local folder="${tree}/services/org.solibre.desktop"

  cmp "${folder}/manifest.kdl" src/org.solibre.desktop/manifest.kdl
  cmp "${folder}/desktop" build/obj/bundles/org.solibre.desktop/desktop
  [[ "$(grep -cv '^//' "${folder}/manifest.kdl")" -eq 0 ]]
  run readelf -d "${folder}/desktop"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libc++.so.1
libc.so
libsolibre-toolkit.so.0" ]]
  [[ "$(sed -n 's/.*(RUNPATH).*Library runpath: \[\(.*\)\]/\1/p' <<<"${output}")" == "/system/current/libraries/org.solibre.toolkit/0:/system/current/libraries/org.llvm.libcxx/1" ]]
  cmp "${folder}/icons/app-1x.pam" build/obj/bundles/org.solibre.desktop/icons/app-1x.pam
  cmp "${folder}/icons/app-2x.pam" build/obj/bundles/org.solibre.desktop/icons/app-2x.pam
}

# Covers: desktop R52, R60
@test "Files' bundle holds the program, a copy of its manifest and its icons, linked to the toolkit (R52, R60)" {
  extract
  local folder="${tree}/applications/files.app"

  cmp "${folder}/manifest.kdl" src/org.solibre.files/manifest.kdl
  cmp "${folder}/files" build/obj/bundles/org.solibre.files/files
  run /opt/solibre-python/bin/python -I -c '
import sys

sys.path.insert(0, ".")
from tools.kdlnodes.parse import parse

nodes = parse(open(sys.argv[1]).read())
assert len(nodes) == 1 and nodes[0].name == "app", nodes
assert nodes[0].props == {"id": "org.solibre.files", "name": "Files", "entry": "files", "icon": "files"}, nodes
' "${folder}/manifest.kdl"
  [[ "${status}" -eq 0 ]]
  [[ -f "${folder}/$(sed -n 's/.*entry="\([^"]*\)".*/\1/p' "${folder}/manifest.kdl")" ]]
  run readelf -d "${folder}/files"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libc++.so.1
libc.so
libsolibre-toolkit.so.0" ]]
  [[ "$(sed -n 's/.*(RUNPATH).*Library runpath: \[\(.*\)\]/\1/p' <<<"${output}")" == "/system/current/libraries/org.solibre.toolkit/0:/system/current/libraries/org.llvm.libcxx/1" ]]
  local icon
  for icon in files folder document; do
    cmp "${folder}/icons/${icon}-1x.pam" "build/obj/bundles/org.solibre.files/icons/${icon}-1x.pam"
    cmp "${folder}/icons/${icon}-2x.pam" "build/obj/bundles/org.solibre.files/icons/${icon}-2x.pam"
  done
}

# Covers: text-editor R13, R18, R31, R37, Q7
@test "Text Editor's bundle holds the program, its manifest that opens text, its icons and the icons it shows of Files', linked to the toolkit alone (R13, R18, R31, R37)" {
  extract
  local folder="${tree}/applications/text-editor.app"
  local files="${tree}/applications/files.app"

  cmp "${folder}/manifest.kdl" src/org.solibre.text-editor/manifest.kdl
  cmp "${folder}/text-editor" build/obj/bundles/org.solibre.text-editor/text-editor
  run /opt/solibre-python/bin/python -I -c '
import sys

sys.path.insert(0, ".")
from tools.kdlnodes.parse import parse

nodes = parse(open(sys.argv[1]).read())
assert len(nodes) == 1 and nodes[0].name == "app", nodes
assert nodes[0].props == {
    "id": "org.solibre.text-editor",
    "name": "Text Editor",
    "entry": "text-editor",
    "icon": "text-editor",
    "opens": "text",
}, nodes
' "${folder}/manifest.kdl"
  [[ "${status}" -eq 0 ]]
  run readelf -d "${folder}/text-editor"
  [[ "$(sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\]/\1/p' <<<"${output}" | LC_ALL=C sort)" == "libc++.so.1
libc.so
libsolibre-toolkit.so.0" ]]
  [[ "$(sed -n 's/.*(RUNPATH).*Library runpath: \[\(.*\)\]/\1/p' <<<"${output}")" == "/system/current/libraries/org.solibre.toolkit/0:/system/current/libraries/org.llvm.libcxx/1" ]]
  local icon scale
  for scale in 1 2; do
    cmp "${folder}/icons/text-editor-${scale}x.pam" "build/obj/bundles/org.solibre.text-editor/icons/text-editor-${scale}x.pam"
    # The icons its Save and Open windows load come from Files' bundle.
    for icon in folder document; do
      [[ -f "${files}/icons/${icon}-${scale}x.pam" ]]
    done
  done
}

# The header of a PAM icon of side pixels (Icon files), as the build writes it.
pam_header() {
  printf 'P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n' "$1" "$1"
}

# Covers: desktop R43, R60, R71
@test "the demo's icons are PAM files of the sizes of their header and no more (R71)" {
  extract
  local folder="${tree}/applications/demo.app/icons" side file size

  for side in 48 96; do
    file="${folder}/demo-$((side / 48))x.pam"
    pam_header "${side}" >"${work}/header"
    size="$(stat -c %s "${work}/header")"
    # Only the header and the size are checked: the pixels may differ between
    # hosts.
    head -c "${size}" "${file}" | cmp - "${work}/header"
    [[ "$(stat -c %s "${file}")" -eq $((size + side * side * 4)) ]]
    cmp "${file}" "build/obj/bundles/org.solibre.demo/icons/demo-$((side / 48))x.pam"
  done
}

# Covers: gui-toolchain R3, R42
@test "libudev.so.1 and gui-check import and define none of the exception symbols (R3)" {
  extract
  local file

  for file in "${tree}/libraries/org.solibre.udev/1/libudev.so.1" \
    "${tree}/commands/org.solibre.gui-check/gui-check"; do
    [[ -e "${file}" ]]
    run nm -D "${file}"
    [[ "${status}" -eq 0 ]]
    [[ "${output}" != *__cxa_throw* && "${output}" != *__cxa_allocate_exception* &&
      "${output}" != *__cxa_begin_catch* && "${output}" != *__gxx_personality_v0* &&
      "${output}" != *_Unwind_Resume* ]]
  done
}

# Covers: gui-toolchain R17
@test "libudev.so.1 exports exactly the names of libudev.map, and every udev_ function libinput imports (R17)" {
  extract
  local udev="${tree}/libraries/org.solibre.udev/1/libudev.so.1"
  local libinput="${tree}/libraries/org.freedesktop.libinput/10/libinput.so.10"
  local imports name

  [[ "$(exported_names "${udev}")" == "$(mapped_names)" ]]
  [[ -n "$(mapped_names)" ]]
  imports="$(nm -D -u "${libinput}" | awk '$2 ~ /^udev_/ { sub(/@.*/, "", $2); print $2 }' | LC_ALL=C sort)"
  [[ -n "${imports}" ]]
  while IFS= read -r name; do
    grep -qx "${name}" <<<"$(exported_names "${udev}")"
  done <<<"${imports}"
}

# Covers: gui-toolchain R10
@test "the strings of every new ELF file hold only the legacy paths of the Unix paths table (R10)" {
  extract
  local file path

  while IFS= read -r file; do
    while IFS= read -r path; do
      [[ -z "${path}" ]] && continue
      printf '%s\n' "${unix_paths[@]}" | grep -qxF -- "${path}" \
        || {
          printf '%s holds %s, which the table does not list\n' "${file}" "${path}" >&2
          return 1
        }
    done < <(legacy_paths_in "${file}")
  done < <(new_elf_files)
}

# Covers: gui-toolchain R10, R40
@test "no RPATH or RUNPATH of a new ELF file names a build path (R10)" {
  extract
  local file entry

  while IFS= read -r file; do
    run readelf -d "${file}"
    run grep -E '\((RPATH|RUNPATH)\)' <<<"${output}"
    for entry in $(grep -o '\[.*\]' <<<"${output}" | tr -d '[]' | tr ':' ' '); do
      [[ "${entry}" == /system/current/libraries/* ]]
      [[ "${entry}" != *build/obj* ]]
    done
  done < <(new_elf_files)
}

# Covers: gui-toolchain R12
@test "libinput and xkbcommon hold the paths the build set and none of the defaults (R12)" {
  extract
  local libinput="${tree}/libraries/org.freedesktop.libinput/10/libinput.so.10"
  local xkbcommon="${tree}/libraries/org.xkbcommon/0/libxkbcommon.so.0"
  local path
  local bundle=/system/current/libraries
  local machine=/library/settings/machine

  for path in "${bundle}/org.freedesktop.libinput/10/libinput" \
    "${machine}/org.freedesktop.libinput/libinput/local-overrides.quirks" \
    "${bundle}/org.freedesktop.libinput/10/libinput/plugins" \
    "${machine}/org.freedesktop.libinput/libinput/plugins"; do
    grep -aqF -- "${path}" "${libinput}"
  done
  for path in "${bundle}/org.xkbcommon/0/xkb" "${bundle}/org.xkbcommon/0/locale" \
    "${machine}/org.xkbcommon/xkb.d" "${machine}/org.xkbcommon/xkb-unversioned.d" \
    "${machine}/org.xkbcommon"; do
    grep -aqF -- "${path}" "${xkbcommon}"
  done
  for path in /usr/share/libinput /etc/libinput /usr/share/X11/xkb /etc/xkb \
    /usr/share/X11/locale xkeyboard-config-2.d xkeyboard-config.d; do
    run grep -aF -- "${path}" "${libinput}" "${xkbcommon}"
    [[ "${status}" -eq 1 ]]
  done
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
