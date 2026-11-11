# mtdev's build settings (gui-toolchain R6, R11): variables only, no rules.
# The Makefile includes this after paths.mk. mtdev has no Meson build, so it
# is configured with the target compiler, out of tree, as Bash's.

MTDEV_ABI_MAJOR := 1
MTDEV_LIB := libmtdev.so.1
MTDEV_LINKS :=

# Cross-compiled for x86-64 Linux with no static library (R11). The triple
# is the GNU one because mtdev's libtool is too old to build a shared library
# for linux-musl; the compiler's own configuration picks the real target.
MTDEV_CONFIGURE_ARGS := --host=x86_64-linux-gnu --disable-static

# <path in src>:<name in the bundle>
MTDEV_LICENCES := COPYING:COPYING
