# Covers: gui-toolchain R12
#
# Needs `make build` first and the volume of intermediate files. The built
# library holds the folders its build options set and none of the defaults
# xkbcommon computes. The full check of R12 is the unix-paths case of the
# library tests.

readonly LIBRARY=build/obj/bundles/org.xkbcommon/libxkbcommon.so.0

@test "libxkbcommon holds the bundle, machine settings and X locale folders its options set" {
  run strings "${LIBRARY}"

  for path in /system/current/libraries/org.xkbcommon/0/xkb \
    /system/current/libraries/org.xkbcommon/0/locale \
    /library/settings/machine/org.xkbcommon \
    /library/settings/machine/org.xkbcommon/xkb.d \
    /library/settings/machine/org.xkbcommon/xkb-unversioned.d; do
    grep -qxF -- "${path}" <<<"${output}"
  done
}

@test "libxkbcommon holds no extension folder derived from xkeyboard-config, and no system folder" {
  run strings "${LIBRARY}"

  [[ "$(grep -c -e 'xkeyboard-config' -e '^/usr/' -e '^/etc/' -e '^/share/' <<<"${output}")" -eq 0 ]]
}
