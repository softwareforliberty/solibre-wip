# libinput's build settings (gui-toolchain R6, R11, R12, R28, R37): variables
# only, no rules. The Makefile includes this after paths.mk and defines
# library_bundle and machine_settings_bundle; meson_library reads it.

LIBINPUT_ABI_MAJOR := 10
LIBINPUT_LIB := libinput.so.10
# Our libudev, libevdev and mtdev, whose prefixes it is built against.
LIBINPUT_LINKS := org.solibre.udev org.freedesktop.libevdev org.bitmath.mtdev
# Our libudev needs libc++, which the linker must find to check what libinput's
# programs link; libinput itself does not link it.
LIBINPUT_LINK_ONLY := org.llvm.libcxx

# Its library folder is the library bundle's, outside the prefix, so the plugin
# folder it compiles in names no build folder. The template installs it into
# the staged tree and reads the library from there.
LIBINPUT_LIBDIR = $(call library_bundle,$(LIBINPUT_BUNDLE),$(LIBINPUT_ABI_MAJOR))

# The quirks folder is `<datadir>/libinput`, so the data directory is the
# library bundle's folder, and the override file is
# `<sysconfdir>/libinput/local-overrides.quirks`, so the settings directory is
# the bundle's machine settings folder. libwacom, Lua plugins, the debug GUI,
# the tests and the documentation are off. libinput has no option for its
# tools: they are built and never shipped, as the bundle holds only the
# library, its licence, its manifest and its quirks.
LIBINPUT_OPTIONS = \
    --datadir=$(call library_bundle,$(LIBINPUT_BUNDLE),$(LIBINPUT_ABI_MAJOR)) \
    --sysconfdir=$(call machine_settings_bundle,$(LIBINPUT_BUNDLE)) \
    -Dlibwacom=false \
    -Dlua-plugins=disabled \
    -Ddebug-gui=false \
    -Dtests=false \
    -Dmtdev=true \
    -Ddocumentation=false

# Its one C++ target, a check that its header compiles as C++, is linked
# without a C++ runtime, as it holds no C++ code.
LIBINPUT_CPP_LDFLAGS := -nostdlib++

# <path in src>:<name in the bundle>
LIBINPUT_LICENCES := COPYING:COPYING
