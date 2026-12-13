# Bash's build settings (R10, R14, R22): variables only, no rules. The
# Makefile includes this after paths.mk, and defines BASH_BUNDLE_PATH and
# SHELL_PATH, the colon-joined bundles of the console shell's PATH.

# Cross mode on both architectures, so configure never runs a test program:
# the host is musl on x86_64, the build machine glibc on whatever runs the
# container.
BASH_CONFIGURE_ARGS := --build=$(shell uname -m)-pc-linux-gnu \
    --host=x86_64-linux-musl --without-bash-malloc --disable-nls \
    --without-curses

# What configure can't test when cross compiling, or finds in musl and
# Solibre lacks (R22). No /dev/fd and /dev/std*, so process substitution
# uses FIFOs, which configure can't see; musl's getcwd allocates; there is no
# confstr, so `command -p` uses STANDARD_UTILS_PATH.
BASH_CONFIGURE_CACHE := bash_cv_dev_fd=absent bash_cv_dev_stdin=absent \
    bash_cv_sys_named_pipes=present bash_cv_getcwd_malloc=yes \
    ac_cv_func_confstr=no

# Guarded defaults in config-top.h and lib/termcap/termcap.c (R22). Inside
# the recipe's double quotes, \" is a quote and '...' stays for the build.
BASH_CPPFLAGS = -DDEFAULT_PATH_VALUE='\"$(SHELL_PATH)\"' \
    -DSTANDARD_UTILS_PATH='\"$(SHELL_PATH)\"' \
    -DDEFAULT_LOADABLE_BUILTINS_PATH='\"$(BASH_BUNDLE_PATH)\"' \
    -DTERMCAP_FILE='\"$(BASH_BUNDLE_PATH)/$(BASH_TERMCAP)\"'

# Optimised and stripped, with no build paths in the debugging information.
BASH_CFLAGS := -O2
BASH_LDFLAGS := -s
