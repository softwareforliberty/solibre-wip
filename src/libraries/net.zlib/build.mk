# zlib's build settings (image-editor R40): variables only, no rules. The
# Makefile includes this after paths.mk. zlib's configure has no
# install-strip and its options aren't autoconf's, so its nine core sources
# are compiled with the toolchain in the library's stamp rule instead, with
# Z_SOLO: inflate, deflate, crc32 and adler32 alone, no gz* file functions.

ZLIB_ABI_MAJOR := 1
ZLIB_LIB := libz.so.1
ZLIB_LINKS :=

# The sources compiled, by name.
ZLIB_SOURCES := adler32 crc32 deflate infback inffast inflate inftrees trees zutil

# The compile options; hidden internals as zlib's configure sets them.
ZLIB_CFLAGS := -O2 -fPIC -DZ_SOLO -DHAVE_HIDDEN

# <path in src>:<name in the bundle>
ZLIB_LICENCES := LICENSE:LICENSE
