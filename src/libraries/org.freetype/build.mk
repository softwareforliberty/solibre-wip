# FreeType's build settings (gui-toolchain R6, R11): variables only, no rules.
# The Makefile includes this after paths.mk and meson_library reads it.

FREETYPE_ABI_MAJOR := 6
FREETYPE_LIB := libfreetype.so.6
# No other bundle: its dependencies are all off.
FREETYPE_LINKS :=

# Meaningful error strings are on for gui-check's messages (R30). Compressed
# and PNG fonts, and the auto-hinter's HarfBuzz hook, are off (the scope's
# fonts are plain TrueType and OpenType).
FREETYPE_OPTIONS := \
    -Derror_strings=true \
    -Dzlib=disabled \
    -Dbzip2=disabled \
    -Dpng=disabled \
    -Dbrotli=disabled \
    -Dharfbuzz=disabled \
    -Dtests=disabled

# <path in src>:<name in the bundle>
FREETYPE_LICENCES := LICENSE.TXT:LICENSE.TXT docs/FTL.TXT:FTL.TXT
