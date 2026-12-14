# libpng's build settings (image-editor R40): variables only, no rules. The
# Makefile includes this after paths.mk. The configuration is
# image-editor.dfa, given to libpng's own scripts/pnglibconf.mak as
# DFA_XTRA; the sources are compiled with the toolchain in the library's
# stamp rule, out of tree, linked to zlib's library.

LIBPNG_ABI_MAJOR := 16
LIBPNG_LIB := libpng16.so.16
LIBPNG_LINKS := net.zlib

# The sources compiled, by name; no hardware optimization is built, so the
# native test build and the image run the same code.
LIBPNG_SOURCES := png pngerror pngget pngmem pngread pngrio pngrtran pngrutil \
    pngset pngtrans pngwio pngwrite pngwtran pngwutil

LIBPNG_CFLAGS := -O2 -fPIC -DPNG_ARM_NEON_OPT=0 -DPNG_INTEL_SSE_OPT=0 \
    -DPNG_MIPS_MSA_OPT=0 -DPNG_POWERPC_VSX_OPT=0 -DPNG_LOONGARCH_LSX_OPT=0

# <path in src>:<name in the bundle>
LIBPNG_LICENCES := LICENSE:LICENSE
