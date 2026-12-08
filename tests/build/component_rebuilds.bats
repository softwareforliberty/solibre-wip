# Covers: console-shell R14, process-identities R20, gui-toolchain R14, display-core R48, toolkit-demo R7, R62, desktop R43, R61, audit-fixes R1, text-editor R32
#
# Needs `make build` first, the vendor volumes and the volume of intermediate
# files. It makes the native goals (`make build` never does) before its first
# test, so a checkout newer than their stamps doesn't show as pending. `make -n` names the components a build would remake, each by the line that
# builds it in the store. The files make always rebuilds (they are
# checked by content) are given with -o, so they don't look newer. A digest
# follows its component's stamp with an empty recipe and keeps its old time
# when its bytes are the same, so `make -n` would take it for out of date
# beside its stamp: each takes its stamp's time for the probe, and is put back
# after. Then a component built against one is named when what the digest
# follows is remade, whether or not its bytes would change, which
# make_noop_build.bats checks with a real build. The vendor volumes are
# read-only, so a pinned version is changed by naming its stamp with -W, and
# the files under src/ by touching them.

forced=(
  build/obj/settings/musl build/obj/settings/bash build/obj/settings/toybox
  build/obj/init-flags build/obj/udev-flags build/obj/gui-check-flags
  build/obj/kdl-flags build/obj/service-kit-flags build/obj/config-flags
  build/obj/toolkit-flags build/obj/demo-flags build/obj/desktop-flags
  build/obj/files-flags build/obj/text-editor-flags
  build/obj/device-helper-flags
  build/obj/process-helper-flags
  build/obj/display-flags
  build/obj/sandbox-musl-flags build/obj/display-graphics-flags
  build/obj/display-worker-flags build/obj/test-client-flags
  build/obj/initramfs.list build/obj/boot/cmdline
  build/obj/boot/os-release build/obj/boot/loader.conf
  build/obj/boot/ukify-args build/obj/boot/boot-tools build/obj/boot/esp.map
  build/obj/boot/main.map
  build/obj/settings/toolchain build/obj/settings/target-c.cfg
  build/obj/settings/target-cxx.cfg build/obj/settings/meson-cross.ini
  build/obj/settings/libcxx build/obj/settings/libcxx-native
  build/obj/settings/native-cxx.cfg build/obj/settings/freetype
  build/obj/settings/harfbuzz build/obj/settings/freetype-native
  build/obj/settings/harfbuzz-native build/obj/settings/meson-native.ini
  build/obj/settings/libevdev build/obj/settings/libinput build/obj/settings/mtdev
  build/obj/settings/libunibreak build/obj/settings/sheenbidi
  build/obj/settings/xkbcommon build/obj/settings/xkeyboard-config
)

musl_pin=vendor/libraries/org.libc.musl/src/.get-version
bash_pin=vendor/commands/org.gnu.bash/src/.get-version
toybox_pin=vendor/commands/net.landley.toybox/src/.get-version
kernel_pin=vendor/kernel/org.kernel.linux/src/.get-version
inter_pin=vendor/fonts/me.rsms.inter/src/.get-version
arabic_pin=vendor/fonts/io.github.notofonts.noto-sans-arabic/src/.get-version
libcxx_pin=vendor/libraries/org.llvm.libcxx/src/.get-version
freetype_pin=vendor/libraries/org.freetype/src/.get-version
harfbuzz_pin=vendor/libraries/io.github.harfbuzz/src/.get-version
libevdev_pin=vendor/libraries/org.freedesktop.libevdev/src/.get-version
mtdev_pin=vendor/libraries/org.bitmath.mtdev/src/.get-version
libinput_pin=vendor/libraries/org.freedesktop.libinput/src/.get-version
xkbcommon_pin=vendor/libraries/org.xkbcommon/src/.get-version
libunibreak_pin=vendor/libraries/io.github.adah1972.libunibreak/src/.get-version
sheenbidi_pin=vendor/libraries/io.github.tehreer.sheenbidi/src/.get-version
xkbdata_pin=vendor/libraries/org.freedesktop.xkeyboard-config/src/.get-version

# The libraries that are built on one another's digests. gui-check, built on
# all of them from objects that follow their digests, is not among them, nor
# are libunibreak and SheenBidi, which are built on no other library: the
# worker's objects follow their digests, and a chain stamp the build remade
# after those objects (harfbuzz, linking while they compile) would make every
# one look out of date.
chain=(udev freetype libevdev mtdev xkbcommon harfbuzz libinput)

identities=build/obj/include/solibre/identities.h
# The init programs' installed copies follow their stamps with an empty
# recipe, as a digest does, so each takes its stamp's time for the probe too:
# "installed stamp" pairs.
installed=(
  "build/obj/init/early-boot build/obj/stamps/init-early-boot"
  "build/obj/init/init build/obj/stamps/init-edition"
)

# Prints what `make -n` would run for the goal in `goal`, which is `_compile`,
# the build's, by default. Takes make's own arguments, such as -W. The files
# make always rebuilds (they are checked by content) are given with -o, so they
# don't look newer. A digest, and the identities header, follow a stamp with an
# empty recipe and keep their old time when their bytes are the same, so `make -n`
# would take them for out of date beside their stamp: each takes its stamp's
# time for the run.
# A component remade to the same bytes (a comment edit in a libudev source)
# leaves its stamp newer than the stamps of the libraries built on it, though
# their digest is not: the stamps of the chain take the newest of them for the
# run.
# The generated codecs of a schema follow its stamp with an empty recipe and
# keep their old time when the generator wrote the same bytes, so they take
# their stamp's time for the run too, or every program built on one would look
# out of date.
# The times come back after. The whole output is read before they do, so a
# reader that stops early cannot keep them from it.
plan() {
  local args=() file name newest="" digests=() stamps=() times=() i header_time
  local codecs=() codec_times=() stamp pair installed_times=()
  for file in "${forced[@]}"; do
    args+=(-o "${file}")
  done
  for name in "${chain[@]}"; do
    file="build/obj/stamps/${name}"
    [[ -e "${file}" ]] || continue
    stamps+=("${file}")
    if [[ -z "${newest}" || "${file}" -nt "${newest}" ]]; then
      newest="${file}"
    fi
  done
  for file in "${stamps[@]}"; do
    times+=("$(stat -c %y "${file}")")
  done
  for file in build/obj/digests/*; do
    [[ -e "build/obj/stamps/${file##*/}" ]] || continue
    digests+=("${file}")
    times+=("$(stat -c %y "${file}")")
  done
  [[ -z "${newest}" ]] || touch -r "${newest}" "${stamps[@]}"
  for file in "${digests[@]}"; do
    touch -r "build/obj/stamps/${file##*/}" "${file}"
  done
  for stamp in build/obj/protogen/protocol/*.stamp; do
    for file in "${stamp%.stamp}.h" "${stamp%.stamp}.cc"; do
      [[ -e "${file}" ]] || continue
      codecs+=("${file}")
      codec_times+=("$(stat -c %y "${file}")")
      touch -r "${stamp}" "${file}"
    done
  done
  header_time="$(stat -c %y "${identities}")"
  touch -r build/obj/stamps/identities "${identities}"
  for pair in "${installed[@]}"; do
    read -r file stamp <<<"${pair}"
    installed_times+=("$(stat -c %y "${file}")")
    touch -r "${stamp}" "${file}"
  done
  make -n "${args[@]}" "$@" "${goal:-_compile}" 2>&1 || true
  for i in "${!stamps[@]}"; do
    touch -d "${times[i]}" "${stamps[i]}"
  done
  for i in "${!digests[@]}"; do
    touch -d "${times[$((${#stamps[@]} + i))]}" "${digests[i]}"
  done
  for i in "${!codecs[@]}"; do
    touch -d "${codec_times[i]}" "${codecs[i]}"
  done
  touch -d "${header_time}" "${identities}"
  for i in "${!installed[@]}"; do
    read -r file _ <<<"${installed[i]}"
    touch -d "${installed_times[i]}" "${file}"
  done
}

# Prints the components a build would remake, one per line, sorted, as one
# line. A build of the store (`tools.store build --name <x>`) names the
# libraries, the toolchain and the commands, a font bundle by `font-<bundle>`;
# a link of the store (`tools.store link --program <stamp>.key`) names the
# programs and libudev and the toolkit, whose keys are the stamps' own.
remade() {
  local steps built linked
  built='musl|bash|toybox|kernel-headers|toolchain|libcxx|libcxx-native|freetype|freetype-native|harfbuzz|harfbuzz-native|libevdev|libinput|mtdev|libunibreak|libunibreak-native|sheenbidi|sheenbidi-native|xkbcommon|xkeyboard-config|font-[a-z0-9.-]+'
  linked='udev|toolkit|demo|desktop|files|text-editor|gui-check|device-helper|display-core|process-helper|display-worker|test-client|config-server|config-probe'
  steps="$(plan "$@")"
  grep -oE -- "/store build --name (${built}) |/store link --program build/obj/stamps/(${linked})\.key " <<<"${steps}" \
    | sed -E 's|^/store build --name (font-)?||; s|^/store link --program build/obj/stamps/||; s|\.key $||; s| $||' \
    | LC_ALL=C sort | tr '\n' ' '
}

# Touches a file, prints what a build would remake, and restores its time.
probe() {
  local reference
  reference="$(mktemp)"
  touch -r "$1" "${reference}"
  touch "$1"
  remade
  touch -r "${reference}" "$1"
  rm -f "${reference}"
}

setup_file() {
  make -s _libcxx-native _harfbuzz-native _unicode-native >/dev/null
}

@test "nothing is remade when nothing changed" {
  [[ "$(remade)" == "" ]]
}

@test "Bash's settings remake Bash alone" {
  [[ "$(probe src/org.gnu.bash/build.mk)" == "bash " ]]
}

@test "Bash's pinned version remakes Bash alone" {
  [[ "$(remade -W "${bash_pin}")" == "bash " ]]
}

@test "toybox's config remakes toybox alone" {
  [[ "$(probe src/net.landley.toybox/config)" == "toybox " ]]
}

@test "toybox's pinned version remakes toybox alone" {
  [[ "$(remade -W "${toybox_pin}")" == "toybox " ]]
}

@test "the kernel's pinned version remakes the kernel headers, the toolchain, libc++, the libraries and toybox" {
  [[ "$(remade -W "${kernel_pin}")" == "config-probe config-server demo desktop device-helper display-core display-worker files freetype gui-check harfbuzz kernel-headers libcxx libevdev libinput libunibreak mtdev process-helper sheenbidi test-client text-editor toolchain toolkit toybox udev xkbcommon " ]]
}

@test "musl's settings remake musl and what follows from it" {
  [[ "$(probe src/org.libc.musl/build.mk)" == "bash config-probe config-server demo desktop device-helper display-core display-worker files freetype gui-check harfbuzz libcxx libevdev libinput libunibreak mtdev musl process-helper sheenbidi test-client text-editor toolchain toolkit toybox udev xkbcommon " ]]
}

@test "musl's pinned version remakes musl and what follows from it" {
  [[ "$(remade -W "${musl_pin}")" == "bash config-probe config-server demo desktop device-helper display-core display-worker files freetype gui-check harfbuzz libcxx libevdev libinput libunibreak mtdev musl process-helper sheenbidi test-client text-editor toolchain toolkit toybox udev xkbcommon " ]]
}

@test "a copied file remakes no component" {
  for file in src/org.gnu.bash/profile src/org.gnu.bash/termcap \
    src/org.libc.musl/manifest.kdl src/org.gnu.bash/manifest.kdl \
    src/net.landley.toybox/manifest.kdl src/org.llvm.libcxx/manifest.kdl; do
    [[ "$(probe "${file}")" == "" ]]
  done
}

# Covers: process-identities R20, scene-workers R56, config-server R64
@test "the sandbox's sources remake the worker, the device helper and the config server alone, which link them, and sandbox-check and the manifest remake no component" {
  for file in src/org.solibre.sandbox/core/filter.c \
    src/org.solibre.sandbox/sys/sandbox.c src/org.solibre.sandbox/sandbox.h; do
    [[ "$(probe "${file}")" == "config-server device-helper display-worker " ]]
  done
  for file in src/org.solibre.sandbox/sandbox-check.c \
    src/org.solibre.sandbox/manifest.kdl; do
    [[ "$(probe "${file}")" == "" ]]
  done
}

# Covers: process-identities R20, gui-toolchain R14
@test "the identities file remakes gui-check, the helpers, the display core, the worker and the config server alone, which read the identities' ids" {
  [[ "$(probe config/identities.kdl)" == "config-server device-helper display-core display-worker gui-check process-helper " ]]
}

# Covers: gui-toolchain R14
@test "a font bundle's fragment remakes that bundle alone" {
  [[ "$(probe src/me.rsms.inter/build.mk)" == "me.rsms.inter " ]]
  [[ "$(probe src/com.jetbrains.mono/build.mk)" == "com.jetbrains.mono " ]]
}

# Covers: gui-toolchain R14
@test "a font package's pinned version remakes the bundle that lists it alone" {
  [[ "$(remade -W "${inter_pin}")" == "me.rsms.inter " ]]
  [[ "$(remade -W "${arabic_pin}")" == "io.github.notofonts.noto-sans " ]]
}

# Covers: gui-toolchain R14, R35
@test "a font manifest remakes no component" {
  for file in src/me.rsms.inter/manifest.kdl \
    src/io.github.notofonts.noto-sans/manifest.kdl \
    src/com.google.noto-color-emoji/manifest.kdl \
    src/com.jetbrains.mono/manifest.kdl; do
    [[ "$(probe "${file}")" == "" ]]
  done
}

# Covers: gui-toolchain R14
@test "libc++'s settings and pinned version remake libc++ and the libraries built against it" {
  [[ "$(probe src/org.llvm.libcxx/build.mk)" == "config-probe config-server demo desktop device-helper display-core display-worker files freetype gui-check harfbuzz libcxx libevdev libinput libunibreak mtdev process-helper sheenbidi test-client text-editor toolkit udev xkbcommon " ]]
  [[ "$(remade -W "${libcxx_pin}")" == "config-probe config-server demo desktop device-helper display-core display-worker files freetype gui-check harfbuzz libcxx libevdev libinput libunibreak mtdev process-helper sheenbidi test-client text-editor toolkit udev xkbcommon " ]]
}

# Covers: gui-toolchain R14, R46
@test "the build's goal never makes the native runtime, and its own goal makes it alone" {
  [[ "$(remade -W "${libcxx_pin}")" == "config-probe config-server demo desktop device-helper display-core display-worker files freetype gui-check harfbuzz libcxx libevdev libinput libunibreak mtdev process-helper sheenbidi test-client text-editor toolkit udev xkbcommon " ]]
  [[ "$(goal=_libcxx-native remade -W "${libcxx_pin}")" == "libcxx-native " ]]
  [[ "$(goal=_libcxx-native probe src/org.llvm.libcxx/build.mk)" == "libcxx-native " ]]
  [[ "$(goal=_libcxx-native remade -W "${musl_pin}")" == "" ]]
  [[ "$(goal=_libcxx-native remade -W "${kernel_pin}")" == "" ]]
}

# Covers: gui-toolchain R14, R34
@test "FreeType's settings and pinned version remake FreeType and HarfBuzz, which links it" {
  [[ "$(probe src/org.freetype/build.mk)" == "display-core display-worker freetype gui-check harfbuzz " ]]
  [[ "$(remade -W "${freetype_pin}")" == "display-core display-worker freetype gui-check harfbuzz " ]]
}

# Covers: gui-toolchain R14
@test "HarfBuzz's settings and pinned version remake HarfBuzz alone" {
  [[ "$(probe src/io.github.harfbuzz/build.mk)" == "display-core display-worker gui-check harfbuzz " ]]
  [[ "$(remade -W "${harfbuzz_pin}")" == "display-core display-worker gui-check harfbuzz " ]]
}

# Covers: gui-toolchain R14, R56
@test "the native FreeType and HarfBuzz are made by their own goals only, on the pins, fragments and libc++" {
  [[ "$(remade -W "${freetype_pin}")" == "display-core display-worker freetype gui-check harfbuzz " ]]
  [[ "$(remade -W "${harfbuzz_pin}")" == "display-core display-worker gui-check harfbuzz " ]]
  [[ "$(goal=_harfbuzz-native remade -W "${freetype_pin}")" == "freetype-native harfbuzz-native " ]]
  [[ "$(goal=_harfbuzz-native probe src/org.freetype/build.mk)" == "freetype-native harfbuzz-native " ]]
  [[ "$(goal=_harfbuzz-native remade -W "${harfbuzz_pin}")" == "harfbuzz-native " ]]
  [[ "$(goal=_harfbuzz-native probe src/io.github.harfbuzz/build.mk)" == "harfbuzz-native " ]]
  [[ "$(goal=_harfbuzz-native remade -W "${libcxx_pin}")" == "freetype-native harfbuzz-native libcxx-native " ]]
  [[ "$(goal=_harfbuzz-native remade -W "${musl_pin}")" == "" ]]
}

# Covers: gui-toolchain R14
@test "libevdev's settings and pinned version remake libevdev and libinput, which is built against it" {
  [[ "$(probe src/org.freedesktop.libevdev/build.mk)" == "display-core gui-check libevdev libinput " ]]
  [[ "$(remade -W "${libevdev_pin}")" == "display-core gui-check libevdev libinput " ]]
}

# Covers: gui-toolchain R14
@test "mtdev's settings and pinned version remake mtdev and libinput, which is built against it" {
  [[ "$(probe src/org.bitmath.mtdev/build.mk)" == "display-core gui-check libinput mtdev " ]]
  [[ "$(remade -W "${mtdev_pin}")" == "display-core gui-check libinput mtdev " ]]
}

# Covers: toolkit-demo R7, R62
@test "libunibreak's and SheenBidi's settings and pinned versions remake each alone, and the worker, which links them" {
  [[ "$(probe src/io.github.adah1972.libunibreak/build.mk)" == "display-worker libunibreak " ]]
  [[ "$(remade -W "${libunibreak_pin}")" == "display-worker libunibreak " ]]
  [[ "$(probe src/io.github.tehreer.sheenbidi/build.mk)" == "display-worker sheenbidi " ]]
  [[ "$(remade -W "${sheenbidi_pin}")" == "display-worker sheenbidi " ]]
}

# Covers: toolkit-demo R7, R62
@test "the native libunibreak and SheenBidi are made by their own goal only, on their pins and fragments alone" {
  [[ "$(goal=_unicode-native remade -W "${libunibreak_pin}")" == "libunibreak-native " ]]
  [[ "$(goal=_unicode-native probe src/io.github.adah1972.libunibreak/build.mk)" == "libunibreak-native " ]]
  [[ "$(goal=_unicode-native remade -W "${sheenbidi_pin}")" == "sheenbidi-native " ]]
  [[ "$(goal=_unicode-native probe src/io.github.tehreer.sheenbidi/build.mk)" == "sheenbidi-native " ]]
  [[ "$(goal=_unicode-native remade -W "${libcxx_pin}")" == "" ]]
  [[ "$(goal=_unicode-native remade -W "${musl_pin}")" == "" ]]
}

# Covers: gui-toolchain R14
@test "xkbcommon's settings and pinned version remake xkbcommon alone" {
  [[ "$(probe src/org.xkbcommon/build.mk)" == "display-core gui-check xkbcommon " ]]
  [[ "$(remade -W "${xkbcommon_pin}")" == "display-core gui-check xkbcommon " ]]
}

# Covers: gui-toolchain R14, R37
@test "the keymap data's options and pinned version remake it alone, not libxkbcommon.so.0" {
  [[ "$(probe src/org.xkbcommon/xkeyboard-config.mk)" == "xkeyboard-config " ]]
  [[ "$(remade -W "${xkbdata_pin}")" == "xkeyboard-config " ]]
}

# Covers: gui-toolchain R14, R37
@test "libxkbcommon's fragment and pin do not remake the keymap data" {
  [[ "$(probe src/org.xkbcommon/build.mk)" == "display-core gui-check xkbcommon " ]]
  [[ "$(remade -W "${xkbcommon_pin}")" == "display-core gui-check xkbcommon " ]]
}

# Covers: gui-toolchain R14, R17
@test "a libudev source, its version script and its header remake libudev, and libinput built against it" {
  [[ "$(probe src/org.solibre.udev/core/uevent.cc)" == "display-core gui-check libinput udev " ]]
  [[ "$(probe src/org.solibre.udev/api/device.cc)" == "display-core gui-check libinput udev " ]]
  [[ "$(probe src/org.solibre.udev/libudev.map)" == "display-core gui-check libinput udev " ]]
  [[ "$(probe src/org.solibre.udev/libudev.h)" == "display-core gui-check libinput udev " ]]
  [[ "$(probe src/org.solibre.udev/build.mk)" == "display-core gui-check libinput udev " ]]
}

# Covers: gui-toolchain R14, R28
@test "libinput's settings and pinned version remake libinput alone" {
  [[ "$(probe src/org.freedesktop.libinput/build.mk)" == "display-core gui-check libinput " ]]
  [[ "$(remade -W "${libinput_pin}")" == "display-core gui-check libinput " ]]
}

# Covers: gui-toolchain R14, R35
@test "a library's manifest remakes no component" {
  [[ "$(probe src/org.solibre.udev/manifest.kdl)" == "" ]]
  [[ "$(probe src/org.freedesktop.libinput/manifest.kdl)" == "" ]]
  [[ "$(probe src/org.freetype/manifest.kdl)" == "" ]]
  [[ "$(probe src/io.github.harfbuzz/manifest.kdl)" == "" ]]
  [[ "$(probe src/org.freedesktop.libevdev/manifest.kdl)" == "" ]]
  [[ "$(probe src/org.bitmath.mtdev/manifest.kdl)" == "" ]]
  [[ "$(probe src/org.xkbcommon/manifest.kdl)" == "" ]]
  [[ "$(probe src/io.github.adah1972.libunibreak/manifest.kdl)" == "" ]]
  [[ "$(probe src/io.github.tehreer.sheenbidi/manifest.kdl)" == "" ]]
}

# Covers: gui-toolchain R14
@test "a gui-check source remakes gui-check alone, and its manifest remakes no component" {
  [[ "$(probe src/org.solibre.gui-check/main.cc)" == "gui-check " ]]
  [[ "$(probe src/org.solibre.gui-check/core/lines.cc)" == "gui-check " ]]
  [[ "$(probe src/org.solibre.gui-check/manifest.kdl)" == "" ]]
}

# Covers: display-core R48
@test "a source of the display core remakes the display core alone, one of a helper that helper alone, one of helper-common both helpers, and a shared one every program that links it" {
  [[ "$(probe src/org.solibre.display/display-core/main.cc)" == "display-core " ]]
  [[ "$(probe src/org.solibre.service-kit/kit/event_loop.cc)" == "config-probe config-server display-core " ]]
  [[ "$(probe src/org.solibre.kdl/core/parser.cc)" == "config-probe config-server display-core display-worker " ]]
  [[ "$(probe src/org.solibre.display/device-helper/main.cc)" == "device-helper " ]]
  [[ "$(probe src/org.solibre.display/device-helper/sys/service.cc)" == "device-helper " ]]
  [[ "$(probe src/org.solibre.display/process-helper/main.cc)" == "process-helper " ]]
  [[ "$(probe src/org.solibre.display/process-helper/sys/service.cc)" == "process-helper " ]]
  [[ "$(probe src/org.solibre.display/helper-common/sys/serve.cc)" == "device-helper process-helper " ]]
  [[ "$(probe src/org.solibre.display/helper-common/core/lines.cc)" == "device-helper process-helper " ]]
  [[ "$(probe src/org.solibre.display/shared/transport.cc)" == "demo desktop device-helper display-core display-worker files process-helper test-client text-editor toolkit " ]]
}

# Covers: scene-workers R58
@test "a source of the worker remakes the worker alone, and one of the test client the test client alone" {
  [[ "$(probe src/org.solibre.display/display-worker/main.cc)" == "display-worker " ]]
  [[ "$(probe src/org.solibre.display/display-worker/core/worker.cc)" == "display-worker " ]]
  [[ "$(probe src/org.solibre.display/test-client/main.cc)" == "test-client " ]]
  [[ "$(probe src/org.solibre.display/test-client/core/client.cc)" == "test-client " ]]
}

# Covers: scene-workers R58
@test "a schema edit remakes only the programs that include its codecs" {
  [[ "$(probe src/org.solibre.display/protocol/devices.kdl)" == "device-helper display-core " ]]
  [[ "$(probe src/org.solibre.display/protocol/processes.kdl)" == "display-core process-helper " ]]
  [[ "$(probe src/org.solibre.display/protocol/worker.kdl)" == "display-core display-worker " ]]
  [[ "$(probe src/org.solibre.display/protocol/app.kdl)" == "demo desktop display-worker files test-client text-editor toolkit " ]]
}

# Covers: scene-workers R58
@test "the generator's own sources remake every program that includes a codec" {
  [[ "$(probe tools/protogen/render.py)" == "demo desktop device-helper display-core display-worker files process-helper test-client text-editor toolkit " ]]
}

# Covers: scene-workers R58
@test "a shared source remakes the programs that link it, and a drawing source those that draw" {
  [[ "$(probe src/org.solibre.display/shared/runtime_layout.cc)" == "demo desktop device-helper display-core display-worker files process-helper test-client text-editor toolkit " ]]
  [[ "$(probe src/org.solibre.display/drawing/geometry.cc)" == "display-core display-worker " ]]
}

# Covers: config-server R64
@test "a source of the server remakes the server alone, one of the probe the probe alone, and a core one both, with the library's" {
  [[ "$(probe src/org.solibre.config/server/main.cc)" == "config-server " ]]
  [[ "$(probe src/org.solibre.config/server/sys/server.cc)" == "config-server " ]]
  [[ "$(probe src/org.solibre.config/probe/main.cc)" == "config-probe " ]]
  [[ "$(probe src/org.solibre.config/probe/sys/opener.cc)" == "config-probe " ]]
  [[ "$(probe src/org.solibre.config/core/client.cc)" == "config-probe config-server " ]]
  [[ "$(probe src/org.solibre.config/file/fixup.cc)" == "config-probe config-server " ]]
  [[ "$(probe src/org.solibre.config/manifest.kdl)" == "" ]]
}

# Covers: display-core R48, R50, R57
@test "the display's manifest, theme and settings remake no component" {
  for file in src/org.solibre.display/manifest.kdl \
    src/org.solibre.display/themes/solibre.kdl \
    src/org.solibre.display/display.kdl \
    src/org.solibre.display/startup.kdl; do
    [[ "$(probe "${file}")" == "" ]]
  done
}

# Whether a build would make the edition image if `$1` were just modified (or
# if nothing were, without an argument). The bundles' files and the digests
# follow their stamps with an empty recipe, as the digests do for remade(), and
# so does the list of toybox's applets, so every one but the file in question
# is given with -o. The plan is read whole,
# so it restores the times before this returns.
image_remade() {
  local args=() file steps
  for file in build/obj/bundles/*/* build/obj/bundles/*/*/* build/obj/digests/* \
    build/obj/toybox-applets; do
    if [[ -f "${file}" && "${file}" != "${1:-}" ]]; then
      args+=(-o "${file}")
    fi
  done
  if [[ -n "${1:-}" ]]; then
    args+=(-W "$1")
  fi
  steps="$(plan "${args[@]}")"
  grep -q 'mkfs\.erofs' <<<"${steps}"
}

# Covers: gui-toolchain R14, R15, R36
@test "the edition image is not remade when nothing changed" {
  if image_remade; then
    return 1
  fi
}

# Covers: gui-toolchain R14, R15, R36
@test "the edition image is remade when a library bundle's file changes" {
  for file in build/obj/bundles/org.llvm.libcxx/libc++.so.1 \
    build/obj/bundles/org.freetype/libfreetype.so.6 \
    build/obj/bundles/org.freetype/FTL.TXT \
    build/obj/bundles/io.github.harfbuzz/libharfbuzz.so.0 \
    build/obj/bundles/org.freedesktop.libevdev/libevdev.so.2 \
    build/obj/bundles/org.bitmath.mtdev/libmtdev.so.1 \
    build/obj/bundles/org.solibre.udev/libudev.so.1 \
    build/obj/bundles/org.freedesktop.libinput/libinput.so.10 \
    build/obj/bundles/org.xkbcommon/libxkbcommon.so.0 \
    build/obj/bundles/io.github.adah1972.libunibreak/libunibreak.so.6 \
    build/obj/bundles/io.github.adah1972.libunibreak/LICENCE \
    build/obj/bundles/io.github.tehreer.sheenbidi/libSheenBidi.so.3 \
    build/obj/bundles/io.github.tehreer.sheenbidi/LICENSE \
    build/obj/bundles/org.xkbcommon/manifest.kdl; do
    image_remade "${file}"
  done
}

# Covers: gui-toolchain R14, R15, R36, R37
@test "the edition image is remade when a quirks file of libinput changes" {
  for file in build/obj/bundles/org.freedesktop.libinput/libinput/*.quirks; do
    image_remade "${file}"
  done
}

# Covers: gui-toolchain R14, R33, R36
@test "the edition image is remade when a font bundle's digest or manifest changes" {
  for font in me.rsms.inter io.github.notofonts.noto-sans \
    com.google.noto-color-emoji com.jetbrains.mono; do
    image_remade "build/obj/digests/font-${font}"
    image_remade "build/obj/bundles/${font}/manifest.kdl"
  done
}

# Covers: gui-toolchain R14, R36, R37
@test "the edition image is remade when the keymap data's digest changes" {
  image_remade build/obj/digests/xkb-data
}

# Covers: gui-toolchain R14, R36
@test "the edition image is remade when gui-check or its manifest changes" {
  image_remade build/obj/bundles/org.solibre.gui-check/gui-check
  image_remade build/obj/bundles/org.solibre.gui-check/manifest.kdl
}

# Covers: gui-toolchain R14
@test "gui-check is relinked when new bytes of a library it links, or of libinput's own libraries, are built" {
  [[ "$(remade -W build/obj/digests/libinput)" == *"gui-check"* ]]
  [[ "$(remade -W build/obj/digests/udev)" == *"gui-check"* ]]
  [[ "$(remade -W build/obj/digests/xkbcommon)" == *"gui-check"* ]]
  [[ "$(remade -W build/obj/digests/freetype)" == *"gui-check"* ]]
  [[ "$(remade -W build/obj/digests/harfbuzz)" == *"gui-check"* ]]
  [[ "$(remade -W build/obj/digests/libcxx)" == *"gui-check"* ]]
  [[ "$(remade -W build/obj/digests/toolchain)" == *"gui-check"* ]]
}

# Covers: display-core R47, R48
@test "the edition image is remade when the display's programs, manifest or theme change" {
  image_remade build/obj/bundles/org.solibre.display/display-core
  image_remade build/obj/bundles/org.solibre.display/device-helper
  image_remade build/obj/bundles/org.solibre.display/process-helper
  image_remade build/obj/bundles/org.solibre.display/manifest.kdl
  image_remade build/obj/bundles/org.solibre.display/themes/solibre.kdl
}

# Covers: toolkit-demo R62
@test "the worker alone is relinked when new bytes of libunibreak or SheenBidi are built" {
  local digest
  for digest in libunibreak sheenbidi; do
    [[ "$(remade -W "build/obj/digests/${digest}")" == *"display-worker"* ]]
    [[ "$(remade -W "build/obj/digests/${digest}")" != *"display-core"* ]]
    [[ "$(remade -W "build/obj/digests/${digest}")" != *"device-helper"* ]]
    [[ "$(remade -W "build/obj/digests/${digest}")" != *"process-helper"* ]]
  done
}

# Covers: display-core R48
@test "the display core is relinked when new bytes of a library it links are built, and the helpers only when the C++ runtime's or the toolchain's are" {
  for digest in libinput udev xkbcommon freetype harfbuzz libcxx toolchain; do
    [[ "$(remade -W "build/obj/digests/${digest}")" == *"display-core"* ]]
  done
  for digest in libinput udev xkbcommon freetype harfbuzz; do
    [[ "$(remade -W "build/obj/digests/${digest}")" != *"device-helper"* ]]
    [[ "$(remade -W "build/obj/digests/${digest}")" != *"process-helper"* ]]
  done
  for digest in libcxx toolchain; do
    [[ "$(remade -W "build/obj/digests/${digest}")" == *"device-helper"* ]]
    [[ "$(remade -W "build/obj/digests/${digest}")" == *"process-helper"* ]]
  done
}

# Covers: text-editor R32
@test "a source of Text Editor remakes it alone, one of Files' folder list remakes Files and it, and a toolkit source relinks only what links the toolkit" {
  [[ "$(probe src/org.solibre.text-editor/main.cc)" == "text-editor " ]]
  [[ "$(probe src/org.solibre.text-editor/core/editor_state.cc)" == "text-editor " ]]
  [[ "$(probe src/org.solibre.text-editor/sys/document_files_save.cc)" == "text-editor " ]]
  [[ "$(probe src/org.solibre.files/browse/core/browser.cc)" == "files text-editor " ]]
  [[ "$(probe src/org.solibre.files/files_main.cc)" == "files " ]]
  [[ "$(probe src/org.solibre.toolkit/api/button.cc)" == "demo desktop files text-editor toolkit " ]]
  [[ "$(probe src/org.solibre.text-editor/manifest.kdl)" == "" ]]
}

# Covers: toolkit-demo R62, desktop R61
@test "a source of the toolkit, its version script or a unit it compiles remakes the toolkit and the demo, the desktop and Files, which link it, and its manifest remakes neither" {
  for file in src/org.solibre.toolkit/core/rows.cc src/org.solibre.toolkit/api/widget.cc \
    src/org.solibre.toolkit/sys/steady_clock.cc src/org.solibre.toolkit/toolkit.map; do
    [[ "$(probe "${file}")" == "demo desktop files text-editor toolkit " ]]
  done
  # The toolkit also compiles the scene rules and the sealed buffers, which the
  # worker (and, for the buffers, the core and the test client) build too.
  [[ "$(probe src/org.solibre.display/scene/rules.cc)" == "demo desktop display-worker files text-editor toolkit " ]]
  [[ "$(probe src/org.solibre.display/shared/sealed.cc)" == "demo desktop display-core display-worker files test-client text-editor toolkit " ]]
  [[ "$(probe src/org.solibre.toolkit/manifest.kdl)" == "" ]]
}

# Covers: toolkit-demo R62
@test "a source of the demo remakes the demo alone, and its manifest remakes no component" {
  for file in src/org.solibre.demo/main.cc src/org.solibre.demo/demo_window.cc \
    src/org.solibre.demo/core/demo_state.cc; do
    [[ "$(probe "${file}")" == "demo " ]]
  done
  [[ "$(probe src/org.solibre.demo/manifest.kdl)" == "" ]]
}

# Covers: desktop R61
@test "a source of the desktop remakes the desktop alone, and one of Files remakes Files alone" {
  [[ "$(probe src/org.solibre.desktop/bar_view.cc)" == "desktop " ]]
  [[ "$(probe src/org.solibre.desktop/core/desktop_state.cc)" == "desktop " ]]
  [[ "$(probe src/org.solibre.files/files_window.cc)" == "files " ]]
  # Files' folder list is also linked into Text Editor (text-editor R32).
  [[ "$(probe src/org.solibre.files/browse/core/browser.cc)" == "files text-editor " ]]
  [[ "$(probe src/org.solibre.desktop/manifest.kdl)" == "" ]]
  [[ "$(probe src/org.solibre.files/manifest.kdl)" == "" ]]
}

# Prints the rasters a build would make, as their names, sorted, on one line.
rasterised() {
  plan | grep -oE -- '-o build/obj/icons/[^ ]+\.png' \
    | sed -E 's|.*/([^/]+)\.png$|\1|' | LC_ALL=C sort | tr '\n' ' '
}

# Covers: desktop R43, R61
@test "nothing is rasterised when nothing changed, and an edited SVG rerasterises its own two rasters alone" {
  local file=src/org.solibre.demo/icons/demo.svg reference

  [[ "$(rasterised)" == "" ]]
  reference="$(mktemp)"
  touch -r "${file}" "${reference}"
  touch "${file}"
  [[ "$(rasterised)" == "demo-1x demo-2x " ]]
  touch -r "${reference}" "${file}"
  rm -f "${reference}"
  [[ "$(rasterised)" == "" ]]
}
