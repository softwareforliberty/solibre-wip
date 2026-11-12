# Covers: console-shell R14, process-identities R20, gui-toolchain R14
#
# Needs `make build` first, the vendor volumes and the volume of intermediate
# files. `make -n` names the work folders a build would remake, each by its
# `rm -rf build/obj/<component>` line. The files make always rebuilds (they are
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
  build/obj/init-flags build/obj/udev-flags build/obj/gui-check-flags build/obj/initramfs.list build/obj/boot/cmdline
  build/obj/boot/os-release build/obj/boot/loader.conf
  build/obj/boot/ukify-args build/obj/boot/boot-tools build/obj/boot/esp.map
  build/obj/settings/toolchain build/obj/settings/target-c.cfg
  build/obj/settings/target-cxx.cfg build/obj/settings/meson-cross.ini
  build/obj/settings/libcxx build/obj/settings/libcxx-native
  build/obj/settings/native-cxx.cfg build/obj/settings/freetype build/obj/settings/harfbuzz
  build/obj/settings/libevdev build/obj/settings/libinput build/obj/settings/mtdev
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
xkbdata_pin=vendor/libraries/org.freedesktop.xkeyboard-config/src/.get-version

# Prints the components a build would remake, one per line, sorted, as one
# line. It probes the goal in `goal`, which is `_compile`, the build's. The toolchain's work folder is its sysroot, which sits beside the
# settings files its stamp depends on. Takes make's own arguments, such as -W.
remade() {
  local args=() file digests=() times=() names i
  for file in "${forced[@]}"; do
    args+=(-o "${file}")
  done
  for file in build/obj/digests/*; do
    [[ -e "build/obj/stamps/${file##*/}" ]] || continue
    digests+=("${file}")
    times+=("$(stat -c %y "${file}")")
    touch -r "build/obj/stamps/${file##*/}" "${file}"
  done
  names="$(make -n "${args[@]}" "$@" "${goal:-_compile}" 2>&1 \
    | grep -oE '^rm -rf build/obj/(musl|bash|toybox|kernel-headers|toolchain/sysroot|libcxx|libcxx-native|freetype|harfbuzz|libevdev|libinput|mtdev|xkbcommon|xkeyboard-config|fonts/[a-z0-9.-]+)$|-soname,libudev\.so\.1|-o build/obj/bundles/org\.solibre\.gui-check/gui-check\.new' \
    | sed -E 's|^-soname,libudev\.so\.1$|udev|; s|^-o .*/gui-check\.new$|gui-check|; s|/sysroot$||; s|.*/||' | LC_ALL=C sort | tr '\n' ' ')"
  for i in "${!digests[@]}"; do
    touch -d "${times[i]}" "${digests[i]}"
  done
  printf '%s' "${names}"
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
  [[ "$(remade -W "${kernel_pin}")" == "freetype gui-check harfbuzz kernel-headers libcxx libevdev libinput mtdev toolchain toybox udev xkbcommon " ]]
}

@test "musl's settings remake musl and what follows from it" {
  [[ "$(probe src/org.libc.musl/build.mk)" == "bash freetype gui-check harfbuzz libcxx libevdev libinput mtdev musl toolchain toybox udev xkbcommon " ]]
}

@test "musl's pinned version remakes musl and what follows from it" {
  [[ "$(remade -W "${musl_pin}")" == "bash freetype gui-check harfbuzz libcxx libevdev libinput mtdev musl toolchain toybox udev xkbcommon " ]]
}

@test "a copied file remakes no component" {
  for file in src/org.gnu.bash/profile src/org.gnu.bash/termcap \
    src/org.libc.musl/manifest.kdl src/org.gnu.bash/manifest.kdl \
    src/net.landley.toybox/manifest.kdl src/org.llvm.libcxx/manifest.kdl; do
    [[ "$(probe "${file}")" == "" ]]
  done
}

# Covers: process-identities R20
@test "the helper's sources, sandbox-check and the identities file remake no component" {
  for file in src/org.solibre.sandbox/core/filter.c \
    src/org.solibre.sandbox/sys/sandbox.c src/org.solibre.sandbox/sandbox.h \
    src/org.solibre.sandbox/sandbox-check.c src/org.solibre.sandbox/manifest.kdl \
    config/identities.kdl; do
    [[ "$(probe "${file}")" == "" ]]
  done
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
  [[ "$(probe src/org.llvm.libcxx/build.mk)" == "freetype gui-check harfbuzz libcxx libevdev libinput mtdev udev xkbcommon " ]]
  [[ "$(remade -W "${libcxx_pin}")" == "freetype gui-check harfbuzz libcxx libevdev libinput mtdev udev xkbcommon " ]]
}

# Covers: gui-toolchain R14, R46
@test "the build's goal never makes the native runtime, and its own goal makes it alone" {
  [[ "$(remade -W "${libcxx_pin}")" == "freetype gui-check harfbuzz libcxx libevdev libinput mtdev udev xkbcommon " ]]
  [[ "$(goal=_libcxx-native remade -W "${libcxx_pin}")" == "libcxx-native " ]]
  [[ "$(goal=_libcxx-native probe src/org.llvm.libcxx/build.mk)" == "libcxx-native " ]]
  [[ "$(goal=_libcxx-native remade -W "${musl_pin}")" == "" ]]
  [[ "$(goal=_libcxx-native remade -W "${kernel_pin}")" == "" ]]
}

# Covers: gui-toolchain R14, R34
@test "FreeType's settings and pinned version remake FreeType and HarfBuzz, which links it" {
  [[ "$(probe src/org.freetype/build.mk)" == "freetype gui-check harfbuzz " ]]
  [[ "$(remade -W "${freetype_pin}")" == "freetype gui-check harfbuzz " ]]
}

# Covers: gui-toolchain R14
@test "HarfBuzz's settings and pinned version remake HarfBuzz alone" {
  [[ "$(probe src/io.github.harfbuzz/build.mk)" == "gui-check harfbuzz " ]]
  [[ "$(remade -W "${harfbuzz_pin}")" == "gui-check harfbuzz " ]]
}

# Covers: gui-toolchain R14
@test "libevdev's settings and pinned version remake libevdev and libinput, which is built against it" {
  [[ "$(probe src/org.freedesktop.libevdev/build.mk)" == "gui-check libevdev libinput " ]]
  [[ "$(remade -W "${libevdev_pin}")" == "gui-check libevdev libinput " ]]
}

# Covers: gui-toolchain R14
@test "mtdev's settings and pinned version remake mtdev and libinput, which is built against it" {
  [[ "$(probe src/org.bitmath.mtdev/build.mk)" == "gui-check libinput mtdev " ]]
  [[ "$(remade -W "${mtdev_pin}")" == "gui-check libinput mtdev " ]]
}

# Covers: gui-toolchain R14
@test "xkbcommon's settings and pinned version remake xkbcommon alone" {
  [[ "$(probe src/org.xkbcommon/build.mk)" == "gui-check xkbcommon " ]]
  [[ "$(remade -W "${xkbcommon_pin}")" == "gui-check xkbcommon " ]]
}

# Covers: gui-toolchain R14, R37
@test "the keymap data's options and pinned version remake it alone, not libxkbcommon.so.0" {
  [[ "$(probe src/org.xkbcommon/xkeyboard-config.mk)" == "xkeyboard-config " ]]
  [[ "$(remade -W "${xkbdata_pin}")" == "xkeyboard-config " ]]
}

# Covers: gui-toolchain R14, R37
@test "libxkbcommon's fragment and pin do not remake the keymap data" {
  [[ "$(probe src/org.xkbcommon/build.mk)" == "gui-check xkbcommon " ]]
  [[ "$(remade -W "${xkbcommon_pin}")" == "gui-check xkbcommon " ]]
}

# Covers: gui-toolchain R14, R17
@test "a libudev source, its version script and its header remake libudev, and libinput built against it" {
  [[ "$(probe src/org.solibre.udev/core/uevent.cc)" == "gui-check libinput udev " ]]
  [[ "$(probe src/org.solibre.udev/api/device.cc)" == "gui-check libinput udev " ]]
  [[ "$(probe src/org.solibre.udev/libudev.map)" == "gui-check libinput udev " ]]
  [[ "$(probe src/org.solibre.udev/libudev.h)" == "gui-check libinput udev " ]]
  [[ "$(probe src/org.solibre.udev/build.mk)" == "gui-check libinput udev " ]]
}

# Covers: gui-toolchain R14, R28
@test "libinput's settings and pinned version remake libinput alone" {
  [[ "$(probe src/org.freedesktop.libinput/build.mk)" == "gui-check libinput " ]]
  [[ "$(remade -W "${libinput_pin}")" == "gui-check libinput " ]]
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
}

# Covers: gui-toolchain R14
@test "a gui-check source remakes gui-check alone, and its manifest remakes no component" {
  [[ "$(probe src/org.solibre.gui-check/main.cc)" == "gui-check " ]]
  [[ "$(probe src/org.solibre.gui-check/core/lines.cc)" == "gui-check " ]]
  [[ "$(probe src/org.solibre.gui-check/manifest.kdl)" == "" ]]
}
