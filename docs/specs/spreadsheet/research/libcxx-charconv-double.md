# Does the project's libc++ (built against musl) provide std::to_chars and std::from_chars for double, including the format and precision overloads?

Checked: 2026-12-14, against LLVM libc++ 18.1.8 (tag llvmorg-18.1.8), the version pinned in vendor/libraries/org.llvm.libcxx/get.sh.

## Answer

The project's libc++ 18.1.8 provides all three floating-point `std::to_chars` overloads for `double`: plain shortest round-trip, `chars_format`, and `chars_format` with an `int precision`. They are compiled into libc++.so.1, and nothing in the project's build turns them off. It does not provide `std::from_chars` for `float`, `double` or `long double`, because in this version `from_chars` exists only for integers. So the Spreadsheet needs a different parser for decimal input.

## Findings

- The pin is `VERSION=18.1.8`, from the llvm-project 18.1.8 source tarball. [1]
- The `<charconv>` synopsis at 18.1.8 declares `to_chars` for `float`, `double` and `long double` in three forms: `(first, last, value)`, `(..., chars_format fmt)` and `(..., chars_format fmt, int precision)`. It declares only one `from_chars`, `from_chars(first, last, see below& value, int base = 10)`, which is the integer form. [2]
- At this tag, `include/__charconv/` contains `from_chars_integral.h` and `from_chars_result.h`, and no floating-point `from_chars` header. There is a `to_chars_floating_point.h`, which declares the nine floating-point `to_chars` overloads, `double` with precision among them. [3][4]
- `src/charconv.cpp` defines those nine overloads using Microsoft's floating-point `to_chars` on top of Ryu (`src/ryu/d2s.cpp`, `d2fixed.cpp`, `f2s.cpp`). It defines no floating-point `from_chars`. These files are always in the library's source list. [5][6]
- libc++'s own C++17 status page at 18.1.8 marks P0067R5 (elementary string conversions) as Partial. Its note says: "`std::(to|from)_chars` for integrals has been available since version 7.0. `std::to_chars` for `float` and `double` since version 14.0. `std::to_chars` for `long double` uses the implementation for `double`." It does not list floating-point `from_chars`. The 19.1.0 status note says the same. [7][8]
- Each floating-point `to_chars` declaration carries `_LIBCPP_AVAILABILITY_TO_CHARS_FLOATING_POINT`. That macro expands to nothing when vendor availability annotations are off. `LIBCXX_ENABLE_VENDOR_AVAILABILITY_ANNOTATIONS` defaults to off, and the project does not set it, so no availability markup applies. The markup only matters on Apple platforms. [4][9][10][11]
- The project's libc++ build options contain nothing that removes `<charconv>` or its floating-point parts. They turn off exceptions and RTTI, set hardening to fast, set `LIBCXX_HAS_MUSL_LIBC=ON` and turn off tests and benchmarks. `to_chars` and `from_chars` report errors through `errc`, not exceptions, so building with exceptions off makes no difference to them. [11][2]
- Long double: because `long double` `to_chars` uses the `double` implementation, x86-64's 80-bit long double gets only double precision. This does not affect `double`. [7]

## Sources

1. Project pin, vendor/libraries/org.llvm.libcxx/get.sh, read 2026-12-14.
2. libc++ `<charconv>` synopsis, https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-18.1.8/libcxx/include/charconv, read 2026-12-14.
3. List of `libcxx/include/__charconv/` at llvmorg-18.1.8 (GitHub contents API), https://api.github.com/repos/llvm/llvm-project/contents/libcxx/include/__charconv?ref=llvmorg-18.1.8, read 2026-12-14.
4. https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-18.1.8/libcxx/include/__charconv/to_chars_floating_point.h, read 2026-12-14.
5. https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-18.1.8/libcxx/src/charconv.cpp, read 2026-12-14.
6. https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-18.1.8/libcxx/src/CMakeLists.txt, read 2026-12-14.
7. libc++ C++17 status, https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-18.1.8/libcxx/docs/Status/Cxx17.rst and .../docs/Status/Cxx17Papers.csv, read 2026-12-14.
8. The same status page at 19.1.0, https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-19.1.0/libcxx/docs/Status/Cxx17.rst, read 2026-12-14.
9. https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-18.1.8/libcxx/include/__availability (lines 69-163, 118-119), read 2026-12-14.
10. https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-18.1.8/libcxx/CMakeLists.txt (option at line 119, config_define at line 782) and include/__config_site.in, read 2026-12-14.
11. Project libc++ build settings, src/libraries/org.llvm.libcxx/build.mk, read 2026-12-14.

## Not settled

- Which parser to use instead of `from_chars<double>` was not researched, because it is a design choice. The options are musl `strtod`, a vendored parser such as fast_float, or one written in-house. Whether musl's `strtod` is independent of the locale at this project's musl pin was not checked either.
- Whether a later libc++ (20 or newer) adds floating-point `from_chars` was not checked, as it does not matter at the pinned version.
- The output format of `to_chars(double, chars_format::general, 15)` follows the standard's `%.15g` rules. The design should apply those rules, which were not restated here.
