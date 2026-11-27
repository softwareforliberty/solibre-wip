# 2. App icons ship as PAM rasters made on the host at build time

The OS has no SVG library and no image decoder, and gains none while the
`-fno-exceptions -fno-rtti` runtime rules out the candidates unchecked.
So each icon is an SVG in its bundle's source folder that the build
rasterises with the host's `rsvg-convert` at 1× and 2×, and ships as two
netpbm PAM files (`P7`, 8-bit straight RGBA): a header of a few text lines
over raw rows, which one small reader in the toolkit parses with no
decompression.

## Considered options

- PNG in the bundle: needs zlib and a PNG decoder in every app, a new
  library on the path of untrusted bundle data.
- A raw RGBA blob with no header: nothing to check the size against, so a
  truncated or mismatched file is read as pixels.
- SVG drawn at run time: on gui.md's Deferred list, until lunasvg or
  ThorVG is checked against the runtime.

## Consequences

- A bundle installed in `/applications` must ship PAM icons; the reader
  treats them as untrusted and is fuzzed.
- Raster bytes may differ between amd64 and arm64 hosts, so no check
  compares them across hosts (desktop spec R71).
