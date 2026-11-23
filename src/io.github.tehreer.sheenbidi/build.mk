# SheenBidi's build settings (gui-toolchain R6, R11): variables only, no
# rules. The Makefile includes this after paths.mk. SheenBidi's own build is
# CMake or Meson; its single unity source is compiled with the toolchain in
# the library's stamp rule instead, which needs neither.

SHEENBIDI_ABI_MAJOR := 3
SHEENBIDI_LIB := libSheenBidi.so.3
SHEENBIDI_LINKS :=

# The unity source's compile options.
SHEENBIDI_CFLAGS := -O2 -fPIC -DSB_CONFIG_UNITY

# <path in src>:<name in the bundle>
SHEENBIDI_LICENCES := LICENSE:LICENSE
