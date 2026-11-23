# libunibreak's build settings (gui-toolchain R6, R11): variables only, no
# rules. The Makefile includes this after paths.mk. libunibreak is an autotools
# package, configured as mtdev is.

LIBUNIBREAK_ABI_MAJOR := 6
LIBUNIBREAK_LIB := libunibreak.so.6
LIBUNIBREAK_LINKS :=

# Cross-compiled for x86-64 Linux with no static library (R11); the GNU triple
# for libtool, as mtdev's.
LIBUNIBREAK_CONFIGURE_ARGS := --host=x86_64-linux-gnu --disable-static

# <path in src>:<name in the bundle>
LIBUNIBREAK_LICENCES := LICENCE:LICENCE
