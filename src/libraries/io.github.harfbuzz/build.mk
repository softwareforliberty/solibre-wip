# HarfBuzz's build settings (gui-toolchain R6, R11): variables only, no rules.
# The Makefile includes this after paths.mk and meson_library reads it.

HARFBUZZ_ABI_MAJOR := 0
HARFBUZZ_LIB := libharfbuzz.so.0
# HarfBuzz links FreeType only; it needs no libc++.so.1 (R6).
HARFBUZZ_LINKS := org.freetype

# Compiled with HarfBuzz's own C++ flags, which disable exceptions and RTTI
# (R6). FreeType is the only font backend. Everything else, and the extra
# libraries 15.x adds (raster, vector, GPU, subset), is off.
HARFBUZZ_OPTIONS := \
    -Dfreetype=enabled \
    -Dglib=disabled \
    -Dgobject=disabled \
    -Dcairo=disabled \
    -Dchafa=disabled \
    -Dpng=disabled \
    -Dzlib=disabled \
    -Dicu=disabled \
    -Dgraphite=disabled \
    -Draster=disabled \
    -Dvector=disabled \
    -Dgpu=disabled \
    -Dsubset=disabled \
    -Dtests=disabled \
    -Dintrospection=disabled \
    -Ddocs=disabled \
    -Dutilities=disabled \
    -Dbenchmark=disabled

# HarfBuzz's C++ is linked without a C++ runtime (-nostdlib++).
HARFBUZZ_CPP_LDFLAGS := -nostdlib++

# <path in src>:<name in the bundle>
HARFBUZZ_LICENCES := COPYING:COPYING
