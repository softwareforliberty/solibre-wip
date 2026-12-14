# 18. Image Editor decodes PNG with a private libpng; icons stay PAM

Image Editor opens and saves PNG files (image-editor R36 to R38), so the OS
gains an image decoder: libpng with zlib, the user's choice in the task's
brief. ADR 0002's premise, that the OS has no image decoder and gains none
while `-fno-exceptions -fno-rtti` rules out the candidates unchecked, no
longer holds for libpng, which has now been checked against the runtime:
it is C, and reports errors by `longjmp`, which is safe as long as no C++
frame is between its `setjmp` and the jump. So only a small C codec in
Image Editor's `png/` folder names `png.h`; the `setjmp` and every libpng
call sit in its C functions, and its callbacks into C++ return normally
and are never on the stack when libpng jumps. libpng (`org.libpng`) is a
private library linked by Image Editor alone, and zlib (`net.zlib`) by
libpng alone (ADR 0016), both cut down to what the codec calls.

ADR 0002's decision stands: icons are still PAM rasters made at build
time.

## Considered options

- **PNG icons through the same libpng:** every app would link a decoder on
  the path of untrusted bundle data, which is 0002's reason against it,
  not only the missing decoder.
- **libpng as a public library:** a promise of a stable ABI to any app, for
  one user today; going public later is a manifest line (ADR 0016).
- **C++ around libpng's `setjmp`:** a jump over a live object with a
  destructor is undefined, and `cert-err52-cpp` refuses `setjmp` in C++.

## Consequences

- Another app that wants PNG asks for a new linker in `org.libpng`'s
  manifest and calls libpng from C, as Image Editor's codec does.
- libpng and zlib are pinned vendored releases, which `scan-dev-image`
  checks (image-editor R41).
