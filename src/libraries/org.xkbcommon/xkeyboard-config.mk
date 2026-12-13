# xkeyboard-config's build settings (gui-toolchain R11, R12, R14, R37):
# variables only, no rules. They are apart from libxkbcommon's so that a change
# rebuilds the keymap data and not libxkbcommon.so.0.

# Native language support and the xorg rules symlinks are off.
XKBDATA_OPTIONS := \
    -Dnls=false \
    -Dxorg-rules-symlinks=false

# Where the install puts the data, under its prefix (its xkb-base).
XKBDATA_BASE := share/xkeyboard-config-2
