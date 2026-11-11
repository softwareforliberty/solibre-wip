# Covers: console-shell R14, process-identities R20
#
# Needs `make build` first, the vendor volumes and the volume of intermediate
# files. `make -n` names the work folders a build would remake, each by its
# `rm -rf build/obj/<component>` line. The files make always rebuilds (they are
# checked by content) are given with -o, so they don't look newer. The vendor
# volumes are read-only, so a pinned version is changed by naming its stamp
# with -W, and the files under src/ by touching them.

forced=(
  build/obj/settings/musl build/obj/settings/bash build/obj/settings/toybox
  build/obj/init-flags build/obj/initramfs.list build/obj/boot/cmdline
  build/obj/boot/os-release build/obj/boot/loader.conf
  build/obj/boot/ukify-args build/obj/boot/boot-tools build/obj/boot/esp.map
)

musl_pin=vendor/libraries/org.libc.musl/src/.get-version
bash_pin=vendor/commands/org.gnu.bash/src/.get-version
toybox_pin=vendor/commands/net.landley.toybox/src/.get-version
kernel_pin=vendor/kernel/org.kernel.linux/src/.get-version

# Prints the components a build would remake, one per line, sorted, as one
# line. Takes make's own arguments, such as -W.
remade() {
  local args=() file
  for file in "${forced[@]}"; do
    args+=(-o "${file}")
  done
  make -n "${args[@]}" "$@" _compile 2>&1 \
    | grep -oE '^rm -rf build/obj/(musl|bash|toybox|kernel-headers)$' \
    | sed 's|.*/||' | LC_ALL=C sort | tr '\n' ' '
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

@test "the kernel's pinned version remakes the kernel headers and toybox" {
  [[ "$(remade -W "${kernel_pin}")" == "kernel-headers toybox " ]]
}

@test "musl's settings remake musl and what follows from it" {
  [[ "$(probe src/org.libc.musl/build.mk)" == "bash musl toybox " ]]
}

@test "musl's pinned version remakes musl and what follows from it" {
  [[ "$(remade -W "${musl_pin}")" == "bash musl toybox " ]]
}

@test "a copied file remakes no component" {
  for file in src/org.gnu.bash/profile src/org.gnu.bash/termcap \
    src/org.libc.musl/manifest.kdl src/org.gnu.bash/manifest.kdl \
    src/net.landley.toybox/manifest.kdl; do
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
