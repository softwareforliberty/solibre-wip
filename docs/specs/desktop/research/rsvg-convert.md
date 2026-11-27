# Does Ubuntu 24.04's rsvg-convert give an exact pixel size and 8-bit non-premultiplied RGBA PNG, and is its output reproducible across runs and across amd64/arm64?

Checked: 2026-11-26, against librsvg 2.58.0 (Ubuntu noble ships
2.58.0+dfsg-1build1, noble-updates/security 2.58.0+dfsg-1ubuntu0.1) and
cairo 1.18.0 (noble 1.18.0-3build1). Read at the upstream 2.58.0 and
1.18.0 sources, not with Ubuntu's patches applied.

## Answer

Yes on size and format. `rsvg-convert --width=W --height=H` without
`--keep-aspect-ratio` renders to a W x H surface, stretching the drawing
if the aspects differ. A whole-number W and H gives exactly W x H pixels;
fractional sizes are rounded up. The PNG is written by cairo from an
ARGB32 surface and un-premultiplied into 8-bit RGBA, colour type 6. But
**if every pixel is opaque, cairo writes 8-bit RGB (colour type 2)
instead**, so a reader must accept both and fill alpha with 255. No
option forces RGBA.

On reproducibility: the PNG writer adds no timestamp or other varying
data (cairo's tIME code is compiled out), so repeated runs with the same
packages should give identical bytes. No source promises that, though,
and none promises identical pixels on amd64 and arm64. librsvg's own
reference tests allow each channel to differ by up to 8 because
floating-point results vary between machines. The spec should not
require cross-architecture byte identity of the rasters. It should
either compare within a tolerance or produce the rasters once and digest
those.

## Findings

- Noble ships librsvg 2.58.0: release 2.58.0+dfsg-1build1, and
  noble-updates/security 2.58.0+dfsg-1ubuntu0.1. `librsvg2-bin` is built
  for amd64 and arm64, among others. [1][2]
- The Dockerfile's dev stage is `ubuntu:24.04` and does not install
  `librsvg2-bin` yet, so it would be a new pinned package. [3]
- `-w/--width` and `-h/--height` take a CSS length; `px` is the default
  unit. `-a/--keep-aspect-ratio` is off by default. [4][5]
- When both width and height are given and there is no `--zoom`, the
  size is `ResizeStrategy::Fit`. Without `keep_aspect_ratio` that returns
  the requested size unchanged. The render then applies
  `cr.scale(final.w / geometry.w, final.h / geometry.h)`, which stretches
  the SVG non-proportionally to fill it. [5]
- The PNG surface is `cairo::ImageSurface::create(ARgb32, ceil(w),
  ceil(h))`, so fractional sizes round up. The man page says the same:
  "final pixel dimensions are rounded up to the nearest pixel". [4][5]
- PNG output is `surface.write_to_png(...)`, with no PNG options of
  librsvg's own. `--format` lists only png, pdf, pdf1.4 to pdf1.7, ps,
  eps and svg; there is no raw-RGBA output. [4][5]
- Cairo 1.18.0 writes an ARGB32 surface at 8 bits per channel. It uses
  `PNG_COLOR_TYPE_RGB_ALPHA` unless `_cairo_image_analyze_transparency`
  reports the image as fully opaque, in which case it uses
  `PNG_COLOR_TYPE_RGB`. Output is non-interlaced. [6]
- For RGBA, cairo un-premultiplies each channel as
  `(c * 255 + alpha / 2) / alpha`, and pixels with alpha 0 become
  (0,0,0,0). The PNG therefore holds straight, non-premultiplied alpha,
  and a premultiplied buffer rebuilt from it may differ by rounding from
  cairo's internal one. [6]
- Cairo always writes a bKGD chunk (white). The tIME chunk sits inside
  `if (0) { ... }`, so no timestamp is written. Nothing else in the
  writer depends on time or randomness. [6]
- librsvg's reference tests compare each RGBA channel with a tolerance.
  The code's default is 8 (`static mut TOLERANCE: u8 = 8`), and
  `RSVG_TEST_TOLERANCE` can override it. The tests README says the
  default is 2 and that the value can be raised "if your machine's
  floating-point unit produces wildly different results". It also warns
  that rsvg-convert lacks the test harness's set-up for reproducible font
  rendering. The code and the README disagree on the default; the code
  at 2.58.0 wins. [7][8]
- Python fallback: the image's Python packages include no imaging
  library (no Pillow, pypng or numpy in `docker/requirements.txt`, and no
  `python3-pil` in the Dockerfile). The standard library's `zlib` and
  `struct` are enough to decode a PNG. The project's
  `tools/imagecmp/png.py` already decodes 8-bit RGB, non-interlaced,
  with all five filters. It rejects colour type 6 and assumes 3 bytes
  per pixel, so for rsvg-convert's output it would need colour type 6
  (4 bytes per pixel) added, plus alpha 255 filled in for opaque RGB
  files. No new dependency is needed. [3][9][10]

## Sources

1. Launchpad, librsvg source package, https://launchpad.net/ubuntu/+source/librsvg, read 2026-11-26.
2. packages.ubuntu.com, librsvg2-bin in noble-updates, https://packages.ubuntu.com/noble-updates/librsvg2-bin, read 2026-11-26.
3. The project's Dockerfile and docker/requirements.txt, /Users/reecefowell/Projects/my-foss/os/.claude/worktrees/desktop-environment/Dockerfile and /Users/reecefowell/Projects/my-foss/os/.claude/worktrees/desktop-environment/docker/requirements.txt, read 2026-11-26.
4. The rsvg-convert(1) man page source at tag 2.58.0, https://raw.githubusercontent.com/GNOME/librsvg/2.58.0/rsvg-convert.rst (GNOME's GitHub mirror), read 2026-11-26.
5. rsvg-convert's source at tag 2.58.0, https://raw.githubusercontent.com/GNOME/librsvg/2.58.0/rsvg_convert/src/main.rs: `ResizeStrategy::apply`, `new_for_png`, `render`, `finish`, and the clap arguments `size_x`/`size_y`/`keep_aspect`/`format`. Read 2026-11-26.
6. cairo 1.18.0's `src/cairo-png.c`, from the release tarball https://cairographics.org/releases/cairo-1.18.0.tar.xz: `unpremultiply_data` and `write_png`. Launchpad lists noble's cairo as 1.18.0-3build1 (https://launchpad.net/ubuntu/+source/cairo). Read 2026-11-26.
7. librsvg 2.58.0's `rsvg/src/test_utils/reference_utils.rs`, https://raw.githubusercontent.com/GNOME/librsvg/2.58.0/rsvg/src/test_utils/reference_utils.rs, read 2026-11-26.
8. librsvg 2.58.0's `rsvg/tests/README.md`, https://raw.githubusercontent.com/GNOME/librsvg/2.58.0/rsvg/tests/README.md, read 2026-11-26.
9. The project's PNG reader, /Users/reecefowell/Projects/my-foss/os/.claude/worktrees/desktop-environment/tools/imagecmp/png.py, read 2026-11-26.
10. Python 3.12's standard `zlib` and `struct` modules (the image's python3 is 3.12.3), as `png.py` already uses them.

## Not settled

- **Cross-architecture identity.** No source states that librsvg, cairo
  and pixman give bit-identical pixels on amd64 and arm64, and nothing
  was run to test it: the researcher installs nothing. Plausible causes
  of small differences include pixman's per-architecture SIMD paths
  (SSE2/SSSE3 against NEON), and GCC's default `-ffp-contract=fast`
  emitting FMA on aarch64 but not on baseline x86-64. These are
  inferences, not read from the sources. librsvg's test tolerance of 8
  per channel is the only owning-source signal of how far results drift.
- **Run-to-run byte identity on one host** is inferred from the code
  (no time or random input in the PNG writer). No source documents it.
  The compressed bytes also depend on the libpng and zlib builds, which
  are the same pinned packages on both architectures but were not
  checked for architecture-specific deflate code.
- **Ubuntu's patches.** The ubuntu0.1 security patch to 2.58.0 was not
  read. It is unlikely to touch sizing or PNG output, but this is
  unverified.
- **Text in icons.** If any icon SVG contains text, the output depends on
  fontconfig and the installed fonts, and the tests README says
  rsvg-convert lacks reproducible font set-up.
