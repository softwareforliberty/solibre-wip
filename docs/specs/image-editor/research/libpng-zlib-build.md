# How do the latest libpng and zlib each build out of tree as a shared library without changing their sources, and which options turn off what Paint doesn't need?

Checked: 2026-12-14, against libpng 1.6.59 (latest 1.6 release tag; 1.7.0 is
still beta, branch libpng16 is at 1.6.60.git) and zlib 1.4 (released
2026-11-05; previous 1.3.2). Neither is vendored in the project yet.

## Answer

**zlib 1.4:** run its hand-written (non-autoconf) `configure` from an empty
build folder (`CC=... CFLAGS=... /path/src/configure --prefix=...`, cross
target via `CHOST` or `--uname=Linux`, not `--host`), then `make
install-libs` / `make install` (zlib has **no `install-strip` target**, so the
project's `CONFIGURE_SCRIPT`, which runs `make install-strip`, cannot be used
unchanged). The result is `libz.so.1.4`, soname `libz.so.1`, linked with
`-Wl,--version-script,<src>/zlib.map`; internals are hidden with
`-DHAVE_HIDDEN` when the compiler supports visibility. `--solo` drops the gz*/
compress/uncompress files and stdio, and libpng works with it because it
always supplies its own `zalloc`/`zfree`. Compiling zlib's `.c` files with our
own rules works too: 9 core files (plus 6 gz/compress files unless `Z_SOLO`).

**libpng 1.6.59:** the release tarball's autoconf `configure` supports VPATH
(run `/path/src/configure --host=x86_64-linux-gnu --disable-static
--disable-tests --disable-tools` from an empty folder, with
`CPPFLAGS=-I<zlib>/include LDFLAGS=-L<zlib>/lib`), giving `libpng16.so.16.59.0`
(soname `libpng16.so.16`) with a generated version script (`PNG16_0 { global:
<every exported API in this configuration>; local: *; }`). CMake (`find_package
(ZLIB)`, `-DZLIB_ROOT=`, `-DPNG_STATIC=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF`)
does the same. Features are turned off, without touching sources, by a
project-owned `.dfa` file passed as `DFA_XTRA` (make variable for autoconf,
cache variable for CMake), which regenerates `pnglibconf.h` with awk; the
prebuilt `scripts/pnglibconf.h.prebuilt` is only the full default
configuration. For our own rules, `scripts/pnglibconf.mak` (with `srcdir=` and
`DFA_XTRA=`) generates `pnglibconf.h` out of tree, and the 15 `png*.c` files
(plus `intel/*.c` on x86-64 unless `-DPNG_INTEL_SSE_OPT=0`) are compiled
against it. 1.6.59 has no APNG support, so there is nothing to turn off there.

## Findings

### zlib 1.4

- zlib 1.4 is the latest release (2026-11-05); 1.3.2 was 2026-02-17. Its
  ChangeLog lists CVE fixes in gzwrite() and infback9, and "Use the generated
  zconf.h when building test programs out of tree". [1][2]
- `configure` is hand-written, not autoconf. It reads `SRCDIR=$(dirname $0)`.
  When run from another folder it compiles with `ZINC='-I. -include zconf.h'`,
  so the `zconf.h` it generates in the build folder (copied from
  `zconf.h.in` and edited) wins over the copy in the sources. Options are
  `--prefix --eprefix --libdir --sharedlibdir --includedir --mandir --static
  --shared --solo --zprefix --const --64 --insecure --uname --archs --debug
  --sanitize --address --memory --undefined --disable-crcvx`. Any other option,
  such as `--host` or `--disable-static`, is "unknown option ignored". For
  cross-compiling it uses `CHOST`, or `CC`, `CFLAGS` and `--uname`. [3]
- On `Linux*`/`*-linux*` it sets `LDSHARED="$cc -shared
  -Wl,-soname,libz.so.1,--version-script,${SRCDIR}zlib.map"`. If the linker
  (such as lld) rejects a version script that names undefined symbols, it adds
  `-Wl,--undefined-version`. `clang` is recognised as gcc-compatible. [3]
- It checks whether `__attribute__((visibility("hidden")))` works and, if so,
  adds `-DHAVE_HIDDEN`, which makes `ZLIB_INTERNAL` hidden (zutil.h). [3][5]
- Makefile.in: `SHAREDLIBV=libz.so.1.4`, `SHAREDLIBM=libz.so.1`. The static
  library is always built unless `--static`, which then turns off the shared
  one: there is no shared-only switch. The targets are `all`, `static`,
  `shared`, `test`, `install-libs`, `install`, `uninstall` and so on, and there
  is **no `install-strip`**. `install` copies `$(SRCDIR)zlib.h` and the build
  folder's `zconf.h`. [4]
- Objects: `OBJZ = adler32 crc32 deflate infback inffast inflate inftrees trees
  zutil` and `OBJG = compress uncompr gzclose gzlib gzread gzwrite`. With
  `--solo`, configure writes `#define Z_SOLO` into the generated `zconf.h` and
  builds only `OBJZ`. [3][4]
- Under `Z_SOLO`, `deflateInit`/`inflateInit` return `Z_STREAM_ERROR` when
  `zalloc` is 0, because `zcalloc`/`zcfree` are not built. libpng always sets
  `zstream.zalloc = png_zalloc` and `zfree = png_zfree` when it creates its
  struct, so libpng works with a `--solo` zlib. [6][7]
- Symbol versioning: `zlib.map` defines nodes `ZLIB_1.2.0`, `ZLIB_1.2.0.2`,
  `ZLIB_1.2.0.8` and later ones. `ZLIB_1.2.0` makes named internals local
  (`inflate_fast`, `zcalloc`, `z_errmsg`, `_*` and others) but has no `local:
  *`. [8]
- CMake alternative: `ZLIB_BUILD_SHARED`, `ZLIB_BUILD_STATIC`,
  `ZLIB_BUILD_TESTING` and `ZLIB_INSTALL` options. It generates its own
  `zlib.map` from the sources' copy and links it with `--version-script`. Its
  SOVERSION is the major version. [9]

### libpng 1.6.59

- Latest stable tag: v1.6.59. The libpng16 branch reads `1.6.60.git`, and the
  1.7.0 tags are betas. libpng has no GitHub releases, only tags. A git tag has
  no `configure`: INSTALL says to run `./autogen.sh` for a git clone, and that
  `configure` ships only in the `*.tar` distributions. [10][11]
- Autoconf: `configure.ac` (automake, VPATH builds) has `--disable-tests`,
  `--disable-tools`, `--enable-hardware-optimizations=no`,
  `--enable-intel-sse=no`, `--with-zlib-prefix` (default `z_`),
  `--with-libpng-prefix`, `--disable-unversioned-links`, and the libtool
  options such as `--disable-static`. On x86-64, Intel SSE (`intel/intel_init.c`,
  `intel/filter_sse2_intrinsics.c`) is on by default. [12][13]
- **How libpng finds zlib (configure):** `AC_CHECK_LIB([z], [zlibVersion])`,
  then `${ZPREFIX}zlibVersion`, or it fails with "zlib not installed". There is
  no pkg-config lookup, so zlib is found through `CPPFLAGS=-I…` and
  `LDFLAGS=-L…`. INSTALL says the `-I` must be in CPPFLAGS, not CFLAGS. [12][11]
- **How libpng finds zlib (CMake):** `find_package(ZLIB REQUIRED)`, linked as
  `ZLIB::ZLIB`. `PNG_BUILD_ZLIB` is deprecated: use `ZLIB_ROOT` (or the
  standard `ZLIB_INCLUDE_DIR`/`ZLIB_LIBRARY`). [14]
- zlib's header is also used when `pnglibconf.h` is generated:
  `pnglibconf.dfa` has `@# include <zlib.h>` and records
  `PNG_ZLIB_VERNUM default @ZLIB_VERNUM`. `pngpriv.h` then fails with "The
  include path of <zlib.h> is incorrect" when `PNG_ZLIB_VERNUM != 0 &&
  PNG_ZLIB_VERNUM != ZLIB_VERNUM`. The prebuilt header sets
  `PNG_ZLIB_VERNUM 0 /* unknown */`, which skips this check. [15][16][17]
- **pnglibconf.h (autoconf):** `BUILT_SOURCES = pnglibconf.h`. The steps are:
  `pnglibconf.c` comes from `awk -f scripts/options.awk` run on `pngconf.h`,
  `scripts/pnglibconf.dfa`, `pngusr.dfa` and `$(DFA_XTRA)` (twice); then cpp
  with `$(CPPFLAGS)` and `scripts/dfn.awk` produce `pnglibconf.out`, which is
  copied to `pnglibconf.h`. `DFA_XTRA` is a plain make variable (not
  AC_SUBST), so it is given as `make DFA_XTRA=/abs/paint.dfa` or in the
  environment. awk is required. [13][11]
- **pnglibconf.h (CMake):** `-DDFA_XTRA=<file>` (generated with awk) or
  `-DPNG_LIBCONF_HEADER=<header>`, but not both. If no awk is found, it falls
  back to `scripts/pnglibconf.h.prebuilt`. The version script is applied only
  when `UNIX AND AWK` and the linker accepts `--version-script` (option
  `ld-version-script`, ON by default). So with `PNG_LIBCONF_HEADER` or without
  awk, the shared library gets **no version script**. [14]
- **pnglibconf.h (own rules):** INSTALL III says `cp
  scripts/pnglibconf.h.prebuilt pnglibconf.h` for the makefiles.
  `scripts/pnglibconf.mak` generates `pnglibconf.h` from `pnglibconf.dfa`,
  `pngusr.dfa` and `$(DFA_XTRA)` with `$(AWK)` and `$(CPP)`, and has a
  `srcdir` variable, so it can run in a build folder. The prebuilt header is
  the full default configuration: STDIO, SIMPLIFIED_*, TEXT, PROGRESSIVE_READ
  and the rest are all on. INSTALL says not to edit `pnglibconf.h` by hand.
  [11][18][16]
- Library sources: `png.c pngerror.c pngget.c pngmem.c pngpread.c pngread.c
  pngrio.c pngrtran.c pngrutil.c pngset.c pngtrans.c pngwio.c pngwrite.c
  pngwtran.c pngwutil.c`, plus the architecture files. `pngprefix.h` is
  included only when `PNG_PREFIX` is defined. [13][14][17]
- **Symbol versioning/exports:** libtool flags are `-no-undefined
  -export-dynamic -version-number 16:59:0`. With GNU-style ld, the link adds
  `-Wl,--version-script=libpng.vers`, otherwise `-export-symbols libpng.sym`.
  `libpng.vers` comes from `scripts/vers.c`, run through cpp with the
  **built** `pnglibconf.h` and `-DPNGLIB_LIBNAME='PNG16_0'`. It emits
  `PNG16_0 {global: <each PNG_EXPORT in png.h>; local: *; };`, so a reduced
  configuration exports only the APIs it builds. CMake names the library
  `png16` with `SOVERSION 16` and `VERSION 16.59.0`. [13][14][19]
- Turning features off: write a `.dfa` file with `everything = off` and then
  `option X on`, as `contrib/pngminim/{decoder,encoder}/pngusr.dfa` do, or with
  individual `option X off` / `chunk X off` lines. `requires` and `enables` in
  `pnglibconf.dfa` turn dependent options off with the ones they depend on.
  The old way, `-DPNG_NO_<option>` in CPPFLAGS, is also read when the header is
  generated. [15][20][11]
- Options relevant to Paint, from `pnglibconf.dfa`:
  - Needed for the low-level read to RGBA: `READ` (and `SEQUENTIAL_READ`),
    `READ_TRANSFORMS`, `READ_EXPAND` (palette, low-bit grey, tRNS to alpha),
    `READ_tRNS`, `READ_GRAY_TO_RGB`, `READ_FILLER` (add alpha), and
    `READ_16BIT` with `READ_SCALE_16_TO_8` or `READ_STRIP_16_TO_8` if 16-bit
    input is reduced to 8. Without `READ_16BIT`, libpng forces 16 to 8 itself,
    and one of the two 16-to-8 methods must be on or the build fails with
    "CONFIGURATION ERROR". `WRITE` is needed for writing. [15][21]
  - `SIMPLIFIED_READ` needs `SEQUENTIAL_READ, READ_TRANSFORMS, SETJMP,
    BENIGN_ERRORS, READ_EXPAND, READ_16BIT, READ_EXPAND_16, READ_SCALE_16_TO_8,
    READ_RGB_TO_GRAY, READ_ALPHA_MODE, READ_BACKGROUND, READ_STRIP_ALPHA,
    READ_FILLER, READ_SWAP, READ_PACK, READ_GRAY_TO_RGB, READ_GAMMA, READ_tRNS,
    READ_bKGD, READ_gAMA, READ_cHRM, READ_sRGB, READ_mDCV, READ_cICP,
    READ_sBIT`. `SIMPLIFIED_WRITE` needs `WRITE, SETJMP, WRITE_SWAP,
    WRITE_PACK, WRITE_tRNS, WRITE_gAMA, WRITE_sRGB, WRITE_cHRM`. [15]
  - Stdio: `option STDIO` and `CONSOLE_IO requires STDIO`.
    `SIMPLIFIED_WRITE_STDIO requires SIMPLIFIED_WRITE STDIO`; simplified write
    without stdio has been allowed since 1.6.22. In png.h,
    `png_image_begin_read_from_file/_stdio` are under `PNG_STDIO_SUPPORTED`, but
    `png_image_begin_read_from_memory` and `png_image_write_to_memory` are not.
    `png_set_read_fn` (pngrio.c) is always built under READ, and only its
    default `fread` callback needs STDIO. So `option STDIO off` leaves memory
    and callback I/O working. [15][19][22]
  - Text: `option TEXT disabled`; `READ_TEXT` and `WRITE_TEXT` enable it. The
    chunks are `chunk tEXt requires TEXT`, `chunk iTXt enables TEXT` and
    `chunk zTXt enables TEXT`. Turning off `READ_TEXT`/`WRITE_TEXT` (or the
    three chunks) removes text support. Other ancillary chunks can be removed
    with `chunk <name> off`, or all at once with `READ_ANCILLARY_CHUNKS` /
    `WRITE_ANCILLARY_CHUNKS` off, but the simplified API needs tRNS, bKGD,
    gAMA, cHRM, sRGB, mDCV, cICP and sBIT. [15]
  - Other removable options: `PROGRESSIVE_READ`, `READ_QUANTIZE`,
    `WRITE_FLUSH`, `MNG_FEATURES`, `READ_USER_TRANSFORM`,
    `WRITE_USER_TRANSFORM`, `UNKNOWN_CHUNKS`, `CONVERT_tIME`, `TIME_RFC1123`,
    `INCH_CONVERSIONS`, `WRITE_WEIGHTED_FILTER`. `USER_LIMITS`/
    `SET_USER_LIMITS` (default width/height limits 1,000,000, chunk malloc
    8,000,000) are worth keeping for untrusted input. [15]
  - APNG: there is no APNG, acTL or fcTL option or code in 1.6.59's
    `pnglibconf.dfa`, so there is nothing to turn off. [15]
- INSTALL ("Removing unwanted object code") warns: "If you are creating or
  distributing a dynamically linked library … you should not remove or disable
  any parts of the library, as this will cause applications linked with
  different versions of the library to fail." The generated version script
  keeps a reduced build self-consistent, but its ABI is not the standard
  libpng16 ABI. [11][19]

## Sources

1. zlib releases (tags/dates), https://api.github.com/repos/madler/zlib/releases, read 2026-12-14.
2. zlib ChangeLog at v1.4, https://raw.githubusercontent.com/madler/zlib/v1.4/ChangeLog, read 2026-12-14.
3. zlib configure at v1.4, https://raw.githubusercontent.com/madler/zlib/v1.4/configure, read 2026-12-14.
4. zlib Makefile.in at v1.4, https://raw.githubusercontent.com/madler/zlib/v1.4/Makefile.in, read 2026-12-14.
5. zlib zutil.h at v1.4, https://raw.githubusercontent.com/madler/zlib/v1.4/zutil.h, read 2026-12-14.
6. zlib deflate.c and zutil.c at v1.4 (Z_SOLO zalloc handling), https://raw.githubusercontent.com/madler/zlib/v1.4/deflate.c, read 2026-12-14.
7. libpng png.c at v1.6.59 (png_zalloc/png_zfree set on create), https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/png.c, read 2026-12-14.
8. zlib zlib.map at v1.4, https://raw.githubusercontent.com/madler/zlib/v1.4/zlib.map, read 2026-12-14.
9. zlib CMakeLists.txt at v1.4, https://raw.githubusercontent.com/madler/zlib/v1.4/CMakeLists.txt, read 2026-12-14.
10. libpng tags, https://api.github.com/repos/pnggroup/libpng/tags, and png.h on branch libpng16, read 2026-12-14.
11. libpng INSTALL at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/INSTALL, read 2026-12-14.
12. libpng configure.ac at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/configure.ac, read 2026-12-14.
13. libpng Makefile.am at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/Makefile.am, read 2026-12-14.
14. libpng CMakeLists.txt at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/CMakeLists.txt, read 2026-12-14.
15. libpng scripts/pnglibconf.dfa at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/scripts/pnglibconf.dfa, read 2026-12-14.
16. libpng scripts/pnglibconf.h.prebuilt at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/scripts/pnglibconf.h.prebuilt, read 2026-12-14.
17. libpng pngpriv.h at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/pngpriv.h, read 2026-12-14.
18. libpng scripts/pnglibconf.mak at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/scripts/pnglibconf.mak, read 2026-12-14.
19. libpng scripts/vers.c and png.h at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/scripts/vers.c, read 2026-12-14.
20. libpng contrib/pngminim/{decoder,encoder}/pngusr.dfa and scripts/options.awk at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/contrib/pngminim/decoder/pngusr.dfa, read 2026-12-14.
21. libpng pngrtran.c at v1.6.59 (16-bit handling without READ_16BIT), https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/pngrtran.c, read 2026-12-14.
22. libpng pngrio.c at v1.6.59, https://raw.githubusercontent.com/pnggroup/libpng/v1.6.59/pngrio.c, read 2026-12-14.
23. Project build rules: src/libraries/*/build.mk and Makefile (`library_common`, `meson_library`, `CONFIGURE_SCRIPT` running `make install-strip`), read 2026-12-14.

## Not settled

- The URL and checksum of the libpng 1.6.59 release tarball (with
  `configure`) were not checked: download.sourceforge.net returned 403 to
  curl. A git tag archive would need `autogen.sh`, and so autotools, in the
  build image.
- Nothing was built: the claims come from reading the build files, not from a
  test build with the project's clang/lld/musl toolchain.
- These are choices for the spec, not facts: low-level API or simplified API
  (which needs many transforms and setjmp), 16-bit kept or reduced to 8,
  zlib `--solo` or full, and whether to reduce libpng at all, given the INSTALL
  warning about reduced shared libraries.
