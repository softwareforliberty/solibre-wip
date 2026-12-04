# Does linking the vendor folders in as symlinks for the seed build, where a checkout has bind mounts, change any store key, so that a checkout would not reuse the seed's outputs?

Checked: 2026-12-04, against the worktree's Makefile, tools/store, scripts/fill-vendor.sh, scripts/vendor-folders.sh and vendor/*/*/get.sh at 11ca0ae3, and the image's pinned tools: Linux 7.3.3, GCC 13.2.0 (Ubuntu 24.04), clang 18.1.3, meson 1.12.1. ccache is installed but nothing in the build uses it.

## Answer

No. No store key changes. Object keys, program keys, build keys and record keys are the same in the seed build and in a checkout build, so a checkout on the seed's commit reuses every seed output. One condition applies: `/os` itself, and the folder each compile runs in, must be a real folder or a mount in the seed build, not a symlink. An object's key covers `os.getcwd()`, which resolves symlinks.

Some entries' bytes would differ from what a checkout would have built itself, because the kernel's Kbuild and meson resolve the source folder with `realpath`. This affects only the contents of the kernel entry and the meson-built library entries (each `meson setup` build in the Makefile). It never affects their keys, so it doesn't stop reuse.

## Findings

**Keys**

- An object's key covers four things: the preprocessed text, the compiler's arguments minus `-I`, `-D`, `-U`, `-isystem`, `-iquote`, `-include` and the output and depfile flags, the `--config` files' contents, and `cwd=str(Path.cwd())` with the compiler's identity. [1][2]
- `Path.cwd()` is `getcwd()`. POSIX says its result contains no symbolic links. [3] Make runs every `store compile` with its working folder at `/os` (`$(CURDIR)`), so `cwd` is `/os` in both builds, provided `/os` is not a symlink. [4]
- A build's key covers the command's text, each `--input` file's contents, the `--key-text` texts, each tool's identity and the keys of the builds it builds on. It never covers where the entry will be. [5][1]
- The vendor builds name their sources by the relative path `vendor/<kind>/<pkg>/src` in the command (for example `sh -c '$(KERNEL_SCRIPT)' sh $(KMAKE)`, where `KMAKE` is `make -C vendor/kernel/org.kernel.linux/src`). The rest of each command is spelled with `$(CURDIR)` = `/os`. [4]
- The vendor input a build key covers is the tracked `vendor/<kind>/<pkg>/get.sh` (`pin_of`), which sits outside the `src` link. [4]
- A tool's identity is its `--version` output and the SHA-256 of the resolved executable. Vendor paths play no part in it. [6]
- The Makefile uses no `realpath` or `abspath`. [4]
- tools/store resolves only the tool's executable path (`identity.py`) and the compile's working folder (`units.py`). [1][6]

**What a key-covered input can see of the vendor paths**

- Only the C++ test and native kinds compile against vendor sources directly, through `NATIVE_UNICODE_INCLUDES = -isystem $(CURDIR)/$(LIBUNIBREAK_SRC)/src -isystem $(CURDIR)/$(SHEENBIDI_SRC)/Headers`. This spelling is `/os/vendor/libraries/.../src/...` in both builds. [4]
- `-isystem` is dropped from the key's arguments. [2]
- These compiles use `TEST_CXX ?= clang++-18`. Clang 18's only resolution of system-header names is in the dependency-file writer (`DependencyFile.cpp`, `-canonical-system-headers`, on by default since 2023). It applies only to system headers in depfile output. [7]
- The store's depfile is made with `-MMD -MP`, which leaves system headers out, so no vendor path reaches a `.d` file. [2]
- GCC's libcpp does rewrite system-header names to their realpath when that is shorter (`maybe_shorter_path`, under `canonical_system_headers` and `sysp`). [8] No `store compile` passes a vendor folder to GCC (`TEST_CC ?= gcc` compiles the C kinds, which get no vendor include), so this does not reach a key. [4]
- `test-data.sum`, which record keys cover, hashes `vendor/*/*/src/.get-version` by relative name. Its contents are the same file through the link or the mount. [4]
- Make follows the link when it checks a stamp's `$(…_SRC)/.get-version` prerequisite. It is the same file in the store, so it has the same mtime in both builds. [4]

**Outputs whose bytes depend on the resolved path (keys unchanged)**

- **Kernel entry** (`bzImage`, `gen_init_cpio`, `config`): Linux 7.3.3 sets `abs_srctree := $(realpath $(dir $(this-makefile)))`. With `O=` elsewhere, `srctree` is that absolute path. In the seed build it is `/store/vendor/linux@7.3.3-<hash>`; in a checkout it is `/os/vendor/kernel/org.kernel.linux/src`. `-fmacro-prefix-map=$(srcroot)/=` strips it from `__FILE__`, so the bzImage may well be byte-identical, but that is not shown. [9]
- **Meson-built entries** (the Makefile's three meson recipes: target libraries, native libraries and xkeyboard-config): meson 1.12.1 normalises the source folder with `os.path.abspath(os.path.realpath(dir))`. Any path it bakes in is the store path in the seed build. [10][4]
- **Kernel headers, musl, bash, toybox, libunibreak, SheenBidi, libc++**: these builds run `$here/$src/configure`, `cp -a "$src/."`, or CMake with `-S "$src/runtimes"` from a logical `pwd`. Nothing found resolves the link, but this was not traced into each upstream build system. [4]

## Sources

1. tools/store/units.py (`compile_unit`, `cwd=str(Path.cwd())`) and tools/store/builds.py (`key_of`), in the worktree at 11ca0ae3, read 2026-12-04.
2. tools/store/key.py (`key_args`, `object_key`, `build_key`) and tools/store/units.py (`_preprocess`, `-MMD -MP`), same, read 2026-12-04.
3. POSIX.1-2024, getcwd(), https://pubs.opengroup.org/onlinepubs/9799919799/functions/getcwd.html, read 2026-12-04.
4. Makefile at 11ca0ae3: lines 245-256 (`KSRC`, `KMAKE`), 605-609 (`NATIVE_UNICODE_INCLUDES`), 753, 974 (`TEST_CXX`, `TEST_CC`), 1001, 1079 (`store compile`), 1185-1189 (`LIST_TEST_DATA`), 1476-1484 (kernel), 2127-2144 (`STORE_BUILD`, `pin_of`, `target_build`), 2809, 2857, 3042 (meson builds); and scripts/vendor-folders.sh, read 2026-12-04.
5. .vibes/two-instances/draft/design.md, Store interface (`seed build`: tree at `/os`, stage at `/os/build/obj`, vendor folders linked at `/os/<package dir>/src`), read 2026-12-04.
6. tools/store/identity.py (`tool_identity`), at 11ca0ae3, read 2026-12-04.
7. clang commit 578a471, "Reland [clang] Canonicalize system headers in dependency file when -canonical-prefixes" (D149187), https://lists.llvm.org/pipermail/cfe-commits/Week-of-Mon-20230501/471976.html, read 2026-12-04.
8. GCC 13.2.0 libcpp/files.cc (`maybe_shorter_path`, `find_file_in_dir`), https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-13.2.0/libcpp/files.cc, read 2026-12-04.
9. Linux v7.3.3 top-level Makefile (`abs_srctree`, `srcroot`, `srctree`, `-fmacro-prefix-map`), https://raw.githubusercontent.com/gregkh/linux/v7.3.3/Makefile, read 2026-12-04.
10. meson 1.12.1 mesonbuild/msetup.py (`validate_core_dirs`), https://raw.githubusercontent.com/mesonbuild/meson/1.12.1/mesonbuild/msetup.py, read 2026-12-04.

## Not settled

- **Clang's `-E` line markers:** I did not read clang 18's preprocessed-output printer. The claim that its line markers keep the header path as spelled (`/os/...`), rather than resolving the link, rests on clang's canonicalization being confined to the dependency-file writer [7]. Comparing the `.key` files of a seed build and a checkout build of one C++ unit that includes libunibreak would confirm it. A difference would change only the keys of the `worker-sys`, `worker-sandboxed`, text and render kinds' units, and the fuzz_text_layout units.
- **Bytes of the kernel and meson entries:** whether they actually differ between a symlinked and a bind-mounted source folder is unmeasured. It does not affect reuse.
- **`/os` in the seed build:** the design says the seed builds "with the tree at `/os`", but not whether `/os` is a real folder or a link. If it is a link, every object key (through `cwd`) and every `$(CURDIR)`-spelled build command changes. Make takes `$(CURDIR)` from `getcwd()` too, though I did not read GNU make's manual on that.
