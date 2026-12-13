# Our libudev's build settings (gui-toolchain R1, R14, R17): variables only,
# no rules. The Makefile includes this after paths.mk and builds the library
# from them.

UDEV_ABI_MAJOR := 1
UDEV_LIB := libudev.so.1
# The version libudev.pc reports: the systemd release this is compatible with.
UDEV_VERSION := 258
# The bundles it links: the C++ runtime.
UDEV_LINKS := $(LIBCXX_BUNDLE)
