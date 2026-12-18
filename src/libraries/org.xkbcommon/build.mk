# libxkbcommon's build settings (gui-toolchain R6, R11, R12): variables only,
# no rules. The Makefile includes this after paths.mk and defines
# library_bundle and machine_settings_bundle; meson_library reads it.

XKBCOMMON_ABI_MAJOR := 0
XKBCOMMON_LIB := libxkbcommon.so.0
XKBCOMMON_LINKS :=

# The keymap data is in the bundle's xkb folder (R37), found nowhere else but
# the machine settings' folder (R12). The X locale root is a folder that
# doesn't exist, which turns Compose off. The versioned and unversioned
# extension paths are set from the same root so no default shows (R12). The
# defaults are xkbcommon's own: rules evdev, model pc105, layout us. X11,
# Wayland, the registry, the tools and the documentation are off.
XKBCOMMON_OPTIONS = \
    --datadir=$(call library_bundle,$(XKBCOMMON_BUNDLE),$(XKBCOMMON_ABI_MAJOR)) \
    -Dxkb-config-root=$(call library_bundle,$(XKBCOMMON_BUNDLE),$(XKBCOMMON_ABI_MAJOR))/xkb \
    -Dxkb-config-versioned-extensions-path=$(call machine_settings_bundle,$(XKBCOMMON_BUNDLE))/xkb.d \
    -Dxkb-config-unversioned-extensions-path=$(call machine_settings_bundle,$(XKBCOMMON_BUNDLE))/xkb-unversioned.d \
    -Dxkb-config-extra-path=$(call machine_settings_bundle,$(XKBCOMMON_BUNDLE)) \
    -Dx-locale-root=$(call library_bundle,$(XKBCOMMON_BUNDLE),$(XKBCOMMON_ABI_MAJOR))/locale \
    -Ddefault-rules=evdev \
    -Ddefault-model=pc105 \
    -Ddefault-layout=us \
    -Denable-tools=false \
    -Denable-x11=false \
    -Denable-wayland=false \
    -Denable-xkbregistry=false \
    -Denable-docs=false \
    -Denable-bash-completion=false

# Its build has no option to leave its test programs out, so only the library
# is built (meson_library's <ID>_TARGETS); the install builds nothing more.
XKBCOMMON_TARGETS := xkbcommon

# <path in src>:<name in the bundle>. xkeyboard-config's COPYING is added as
# xkb/COPYING by its own rule.
XKBCOMMON_LICENCES := LICENSE:LICENSE
