# libevdev's build settings (gui-toolchain R6, R11): variables only, no
# rules. The Makefile includes this after paths.mk and meson_library reads it.

LIBEVDEV_ABI_MAJOR := 2
LIBEVDEV_LIB := libevdev.so.2
LIBEVDEV_LINKS :=

# The tests, the tools and the documentation are off. Its uinput helpers
# (libevdev_uinput_*) stay in the library; gui-check makes its keyboard itself.
LIBEVDEV_OPTIONS := \
    -Dtests=disabled \
    -Dtools=disabled \
    -Ddocumentation=disabled

# <path in src>:<name in the bundle>
LIBEVDEV_LICENCES := COPYING:COPYING
