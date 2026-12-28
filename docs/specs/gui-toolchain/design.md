# Design: gui-toolchain

## Kind of software

Three kinds, extending `docs/specs/console-shell/design.md` and
`docs/specs/process-identities/design.md`, whose conventions this design
keeps (stamp rules, `INSTALL_TO`, settings files, `build.mk` fragments,
`check-lines.sh` rules, test kinds, the audit's Mull and non-root runs):

- **OS components** (the OS components guide, and the Libraries guide for
  its C interface): our libudev is a system library with a pure core, thin
  `sys/` edges, a device layer that composes them, and a C interface over
  opaque handles. `gui-check` is a small command with a pure core and edges
  over libinput, xkbcommon, FreeType, HarfBuzz, uinput and `fork`.
- **Build tooling** (the rules for all software, scaled to scripts): the
  toolchain, the C++ runtime, the vendored libraries, the fonts, the fetch
  helper's new archive kinds, and the edition image's new entries.
- **Gates:** the C++ guide's tools added to `scripts/check` and
  `scripts/audit`.

## Approach

The toolchain is the build image's Clang 18 driven by generated Clang
**config files**, so every build system takes one compiler command. A
`toolchain` component assembles a sysroot under `build/obj` from musl's
prefix, the kernel's UAPI headers and the cross GCC's `libgcc`. libc++ and
libc++abi are built from the vendored `llvm-project` with CMake, twice: for
the target into `libc++.so.1`, and natively for the test programs (R46).
Each Meson library is built from one Make template with a generated cross
file, seeing through `pkg-config` only the libraries its Links row names.
Every library component publishes a **digest** of what its dependents build
against, installed only when it changes, and dependents depend on the
digest, so a rebuild with the same bytes rebuilds nothing after it (R14,
R15). Our libudev and `gui-check` compile object by object with our flags,
as the sandbox helper does. Fonts, licences, quirks and keymap data are
copied into `build/obj/bundles/`, and the edition image stages it all.

Alternatives considered, each an unattended decision:

- **Clang config files** (`--config=`), generated into
  `build/obj/toolchain/`. Not chosen: wrapper scripts, a second program per
  compiler; the flags repeated in each build system's own variables.
- **A copied sysroot** with musl's files, the kernel headers and
  `libgcc.a`, `libgcc_eh.a`, `crtbeginS.o` and `crtendS.o` from the cross
  GCC. Its paths are the same on both architectures, so the amd64 audit
  image uses the arm64 build's toolchain. Not chosen: pointing at the GCC
  folder, whose path differs by architecture; compiler-rt's builtins and
  crt files from the vendored source, a further build with its own
  bootstrapping (the fallback if `libgcc` fails the spike).
- **binutils' x86-64 `ld`** through `--ld-path`, already in the image. Not
  chosen: `lld-18`, one more tool.
- **Meson** for every library that has it (all but mtdev). One cross file
  and one template. Not chosen: the autotools builds some still ship.
- **`PKG_CONFIG_LIBDIR` set to the Links row's prefixes**, so no host `.pc`
  file is ever found and a library can't link a bundle its row doesn't
  name. Not chosen: `PKG_CONFIG_PATH`, which adds to the host's.
- **Digest files** for "the outputs of the libraries it links" (R14). Not
  chosen: depending on the stamps, as Bash does on musl, which rebuilds
  libinput after a comment edit in our libudev.
- **libudev layers `core/`, `sys/`, `device/`, `api/`.** `device/` composes
  the core with the edges, so `api/` only converts C values and `errno`.
  Not chosen: the composition in `api/`, which mixes logic into the C
  boundary.
- **Path resolution in the core over a link-reading port, and `openat`
  beneath one root descriptor** (R18, R26). Not chosen: `openat2` with
  `RESOLVE_BENEATH`, which musl has no wrapper for and Docker's seccomp
  profile may refuse in the gate.
- **Enumeration walks `devices/`**, keeping each folder with a `uevent`
  file: the spec's definition of a device. Not chosen: the
  `class/<subsystem>` and `bus/<subsystem>` lists, a second path to test.
- **The monitor's datagrams through a port**, so a test can hand it a
  kernel-sent message, which no socket in a test can produce. Not chosen:
  real sockets only, which leaves R24's accepted path untested natively.
- **A linker version script** exports exactly R17's functions, with
  `-fvisibility=hidden`. Not chosen: visibility attributes alone, which
  leave libc++'s template instances exported.
- **One copy rule per font bundle**, its files listed in its `build.mk`.
  Upstream names such as `NotoSansArabic[wdth,wght].ttf` would be globs or
  argument separators as Make targets. Not chosen: a rule per file.
- **The keymap tree synced with `rsync --checksum`**, whose files are
  known only after the build. Not chosen: a rule per file.
- **The Clang Static Analyzer through clang-tidy's `clang-analyzer-*`
  checks.** Not chosen: `scan-build` with Bear, two more tools.
- **The gate's C++ checks run natively** over every file that needs only
  the standard library, kernel headers and the generated headers. The audit
  checks `gui-check`'s library edges after its build, with the include
  folders the build made. Not chosen: a target build in the gate.
- **A `.clang-format` in each C++ folder**, the C++ guide's file, so
  editors and the gate apply it and the C sources keep the root file (Q2).
  clang-format 18 has no separate C language. The file lives once, in
  `src/libraries/org.solibre.udev/`, and the other three are relative symlinks to
  it, so the style can't drift. Not chosen: `--style=file:` in the gate,
  which editors don't follow; byte-identical copies with a gate check.

## Components

### Fetching: `scripts/fetch-release.sh`, `vendor/*/*/get.sh`

- **Job:** R7, R8.
- **Depends on:** `curl`, `gpg`, `gpgv`, `sha256sum`, `tar`, `unzip`,
  `vendortree`.
- **Interface:**
  - `fetch-release.sh <package dir> <name> <version> <url> <sha256>
    [<signature url> <fingerprint>]` takes a `.tar.gz`, `.tar.xz`,
    `.tar.bz2` or `.zip` archive, chosen by the URL's suffix. It extracts
    into the temporary folder, then moves the single top folder's contents
    into `src/` when the archive held only that folder, and everything
    otherwise.
  - `fetch-release.sh --files <package dir> <name> <version> <url> <sha256>
    [<url> <sha256>...]` verifies every file, then stores each as is under
    its URL's file name. Noto Color Emoji's `get.sh` uses it.
  - Sixteen new `get.sh` files, one per row of
    [Vendored sources](spec.md#vendored-sources), with signing keys for
    LLVM, FreeType, libevdev and xkeyboard-config. mtdev's release has no
    signature, so its `get.sh` passes only the SHA-256.

### Toolchain: the Makefile's toolchain section and `build/obj/toolchain/`

- **Job:** R1, R2, R6, R40's link side.
- **Depends on:** musl's prefix, the kernel headers, the cross GCC's runtime
  files, `clang-18`, binutils' `x86_64-linux-gnu-ld`.
- **Interface:**
  - Makefile constants: `CXX_LANGUAGE := -std=c++23 -fno-exceptions
    -fno-rtti` and `CXX_WARNINGS`, the Warnings row. Our target C++ is
    compiled with `--config=target-cxx.cfg $(CXX_LANGUAGE) $(CXX_WARNINGS)
    -O2`, and the native tests with the native config and the same two
    variables (R46). `_print-cxx-flags` prints the native set for the gate, and
    `_print-target-link-flags` the link flags a target program gets, for
    the toolchain bats file.
  - A stamp rule `toolchain`, on musl's and the kernel headers' stamps and
    `build/obj/settings/toolchain`, builds `build/obj/toolchain/sysroot/`
    in the layout Clang's Linux driver expects for `x86_64-linux-musl`. It
    finds the GCC files through `$(CC) -print-file-name=`. It also depends
    on `target-c.cfg`, `target-cxx.cfg` and `meson-cross.ini`, and installs
    `build/obj/digests/toolchain`, the SHA-256 of every sysroot file, of
    those three files and of `TARGET_LDFLAGS`, so a compile or link flag
    edit rebuilds and relinks everything built with them (R14). `native-cxx.cfg` is a prerequisite of every native C++
    test object instead.
  - Settings files, each FORCE and installed only when changed, in
    `build/obj/settings/` with the other settings files, so that the install
    that runs on every build is not a step of R13's rule:
    - `target-c.cfg`: `--target=x86_64-linux-musl`, `--sysroot` and
      `-rtlib=libgcc`.
    - `target-cxx.cfg`: those, plus `-nostdinc++`, `-isystem` of the
      runtime's headers and `-L` of its prefix.
    - `native-cxx.cfg`: the native runtime's headers, library and
      `-rpath`.
    - `meson-cross.ini`: the binaries, `[host_machine]` for x86-64 Linux,
      and `needs_exe_wrapper = true`.
  - `TARGET_LDFLAGS`, the link-only flags kept out of the config files so
    no compile warns of an unused argument: `--ld-path`, the loader as
    `--dynamic-linker`, `-static-libgcc`, `--enable-new-dtags` and
    `--as-needed`. `runpath_flags`, given bundle ids, makes `-Wl,-rpath`
    of their library bundle folders and `-Wl,-rpath-link` of their
    `build/obj/bundles/` folders (R40).

### C++ runtime: `src/libraries/org.llvm.libcxx/`, components `libcxx` and `libcxx-native`

- **Job:** R4, R5, R46.
- **Depends on:** the vendored `llvm-project`, the toolchain, `cmake`,
  `ninja`.
- **Interface:**
  - `build.mk`: `LIBCXX_ABI_MAJOR := 1`; `LIBCXX_CMAKE_OPTIONS`, shared by
    both builds: `libcxx;libcxxabi` from `runtimes/`, exceptions and RTTI
    off in both libraries, `LIBCXX_HARDENING_MODE=fast`, libc++abi merged
    into the shared `libc++.so.1` (`LIBCXX_ENABLE_STATIC_ABI_LIBRARY`), no
    static library, unwinder, tests or benchmarks; `LIBCXX_TARGET_OPTIONS`
    for the target build only: `LIBCXX_HAS_MUSL_LIBC`, Linux x86-64, the C
    config for both compilers, and try-compiles that build a static library;
    the licence `libcxx/LICENSE.TXT:LICENSE.TXT`.
  - `libcxx`: a stamp rule on the pin, `build.mk`, its settings file (every
    option and flag its CMake run gets, the target compiler and linker flags
    included) and the toolchain's digest. It configures `build/obj/libcxx/` and installs
    into its prefix. Outputs: `libc++.so.1` and
    `build/obj/digests/libcxx` (headers and library).
  - `libcxx-native`: the same source and shared options with `clang-18`
    for the image's own architecture, into `build/obj/libcxx-native/`, on
    the pin, `build.mk` and its settings file only (R14). Only the native
    C++ test programs depend on it, so `make build` never builds it (R46).

### Vendored libraries: `src/<kind>/<bundle>/build.mk` and the `meson_library` template

- **Job:** R6, R10 to R12, R28's build, R34, R37.
- **Depends on:** the toolchain, the runtime, the Links rows' digests,
  `meson`, `ninja`, `pkg-config`.
- **Interface:**
  - Each fragment sets, for its component (`freetype`, `harfbuzz`,
    `libevdev`, `mtdev`, `libinput`, `xkbcommon`): its ABI major, its
    Meson options ([Library options](spec.md#library-options)), its Links
    as bundle ids, its library's file name, and its licences as
    `<path in src>:<name in bundle>` words. A fragment whose library
    folder lies outside the prefix (libinput's) sets it as `<ID>_LIBDIR`, a
    hierarchy path, and one whose linker must find the libraries its Links
    need in turn (libinput's, for our libudev's libc++) sets them as
    `<ID>_LINK_ONLY`, bundle ids that join the link as `-rpath-link` and not
    as a runpath. It holds no rule and names no build path.
  - The template derives everything else from those variables: the bundle,
    the prefix, the digest, the library's path, whether its folder is the
    prefix's `lib` or `<ID>_LIBDIR` (once, as `<ID>_BUILT`, the path the
    library is copied from, and the `--libdir` flag) and the bundle's staged file
    list (the library, the licences' names and `manifest.kdl`). No other
    Makefile list or map names a library; libc++'s licence uses the same
    copy rule.
  - `$(eval $(call meson_library,<component>))` makes the settings file and
    a stamp rule on the pin, the fragment, the settings file and the
    toolchain's, runtime's and Links' digests. The recipe removes
    `build/obj/<component>/`, runs `meson setup` with the cross file,
    `--buildtype=release`, the absolute prefix `build/obj/<component>/prefix`,
    `--libdir` (`lib`, or the fragment's `<ID>_LIBDIR`), the options, and
    link arguments from `TARGET_LDFLAGS` and `runpath_flags`.
    `PKG_CONFIG_LIBDIR` is set to the Links' `<prefix>/lib/pkgconfig`
    folders. It then compiles, runs `meson install --strip` with
    `--destdir build/obj/<component>/stage`, so a folder option outside the
    prefix writes nothing outside `build/obj`, and moves `stage<prefix>` to
    the prefix. It copies the library under its soname from its library
    folder into the bundle folder, and installs the digest. Licences have
    copy rules of their own.
  - **The prefix is each library's one installed tree.** Its `.pc` files'
    `prefix=`, `-I` and `-L` name it, and every consumer reads it:
    dependents' `PKG_CONFIG_LIBDIR`, the digest (the prefix's `include`
    and `lib`, and the bundle's library file), `gui-check`'s `-isystem`
    folders and the library copy. The one thing read from the staged tree
    is a library outside the prefix, as `stage<ID_LIBDIR>/<library>`:
    libinput's. The data and settings folders staged there are read by
    nothing; the quirks are copied from the source. mtdev and our libudev
    write their prefixes directly, in the same layout.
  - **libinput:** the data and settings directory options give the quirks
    and override paths of [Library options](spec.md#library-options),
    built from the path helpers in [Build](#build-the-makefile). Its
    install is limited so that nothing lands outside `build/obj` (spike:
    `--tags` or `--destdir`). Each `quirks/*.quirks` file of its source has
    a copy rule into `libinput/` (R37). It depends on our libudev's digest
    and finds `libudev.pc` in our libudev's prefix.
  - **mtdev:** its own stamp rule, as Bash's: `configure --host` with the
    target config, out of tree, installed into its prefix.
  - **xkeyboard-config:** `src/libraries/org.xkbcommon/xkeyboard-config.mk` holds its
    options, so they rebuild the keymap data and not `libxkbcommon.so.0`
    (R14). Its stamp rule runs `meson setup` with no cross file (it has no
    compiled parts), installs into its prefix, then syncs the folder
    `xkb-base` names into `build/obj/bundles/org.xkbcommon/xkb/` with
    `rsync -rL --checksum --delete`. It adds `COPYING` and installs
    `build/obj/digests/xkb-data`, the tree's listing with each file's hash
    (R37).

### Our libudev: `src/libraries/org.solibre.udev/`

- **Job:** R17 to R27.
- **Depends on:** the C++ standard library; `sys/` on the C library and
  the kernel's UAPI headers; `api/` on `<solibre/paths.h>`.
- **Layout:** `libudev.h` (the only public header), `libudev.map` (the
  version script, the one list of exports), `manifest.kdl`, and `core/`,
  `sys/`, `device/`, `api/`. Each layer includes only the layers below it:
  core, then sys, then device, then api. Everything is in namespace
  `solibre::udev`.
- **Interface:**
  - `libudev.h`: R17's functions with libudev's C signatures, the opaque
    struct declarations and the `udev_list_entry_foreach` macro, inside
    `extern "C"` under `__cplusplus`. A `NOLINT` block names the C
    interface as the reason for its names.
  - `core/` (no system calls; standard headers and `<fnmatch.h>` only):
    - `ports.h`: `class LinkReader`, whose
      `ReadLink(std::string_view relative)` returns
      `std::expected<std::optional<std::string>, int>`; `struct Datagram
      { std::string_view bytes; std::uint32_t sender; bool truncated; }`;
      and `class UeventSource`, whose `Receive()` returns
      `std::expected<std::optional<Datagram>, int>`, with `Fd()`.
    - `syspath.h`: `ResolveSyspath(std::string_view path, std::string_view
      root, const LinkReader &)`. It maps the `/sys/` alias, resolves `..` and up
      to 40 links, and gives the path relative to the root, or `EINVAL`
      (R18); a missing entry is not an error, the device layer's `ENODEV`.
      `SplitPath`, `JoinPath` and `LastComponent` are here too, so
      `device/` keeps no copies. The alias is the one absolute literal, suppressed for the
      opengrep rule with R18 as the reason.
    - `uevent.h`: `ParseUeventFile(std::string_view)` gives `Properties`,
      an ordered `std::vector` of name and value pairs.
      `AcceptUevent(const Datagram &)` gives `std::optional<Uevent>`
      (action, devpath, subsystem, properties), empty for each of R24's
      drops.
    - `input_id.h`: `ParseBitmask(std::string_view)`, and
      `InputIdProperties(const Capabilities &)`, which gives R21's
      properties from a device's `capabilities/*` masks, `properties` mask
      and bus type (the bus decides whether a mouse is also a pointing
      stick). It is written from systemd 258's documented rules and
      observed results, not copied from its source, as the bundle carries
      no systemd licence.
    - `match.h`: `DeviceFilter` and `MonitorFilter` with `Matches` (R22,
      R23), and the subsystem-and-devtype test that
      `udev_device_get_parent_with_subsystem_devtype`'s walk over a
      device's parent handles applies; `properties.h`: `DeviceProperties(...)`, R19's devnode,
      R20's set, and `Devnum` with its inverse `SplitDevnum`.
  - `sys/`, the only code that makes system calls:
    - `unique_fd.h`, header only.
    - `sysfs.cc`: `Sysfs`, a `LinkReader`. `Sysfs::Open(std::string_view
      root)` holds the root opened `O_PATH | O_DIRECTORY` and the root's
      path, which `Root()` gives for building syspaths. `ReadAttribute`,
      `ReadLink`, `ListDirectory` and `Exists` take relative paths only and use
      `openat`, `readlinkat` and `fdopendir` on that descriptor with
      `O_NOFOLLOW | O_CLOEXEC`. Each returns `std::expected<…, int>`.
    - `netlink.cc`: `NetlinkSource`, a `UeventSource`, owns a
      non-blocking, close-on-exec `NETLINK_KOBJECT_UEVENT` socket bound to
      group 1. It reports the sender's port id and `MSG_TRUNC`.
  - `device/`:
    - `context.h`, header only: `class Context`, made by
      `Context::Open(std::string_view sysfs, std::string devices)`, owns
      the `Sysfs` and the devices root. It is the one holder of both
      roots.
    - `device.cc`: `struct Device`, a value: syspath, sysname, subsystem,
      devtype, devnum, devnode, action and properties.
      `LoadDevice(const Context &, std::string_view path)` gives `ENODEV`
      for a folder with no `uevent` file, and for any resolved path that is
      not beneath `devices/`. With it come
      `LoadDeviceByDevnum`, `LoadParent` (the nearest parent device, with
      no filter) and `ReadSysattr`.
    - `scan.cc`: `ScanDevices(const Context &, const DeviceFilter &)`,
      the sorted syspaths of R22.
    - `monitor.cc`: `class Monitor`, built over a
      `std::unique_ptr<UeventSource>`, holds the filters.
      `Receive(const Context &)` works out R21's properties when a message
      is received (R23).
  - `api/`, the only `extern "C"` definitions and the only code that sets
    `errno`:
    - `handles.h`, header only, defines `struct udev`, `udev_device`,
      `udev_enumerate`, `udev_list_entry` and `udev_monitor`. Each holds
      its C++ value, a reference count and the references it keeps (a
      device its context and its parent, an enumerator its entries)
      (R27). It declares the internal `MakeContext(std::string_view sysfs,
      std::string_view devices)`, which lets the tests give fake roots;
      `udev_new` gives it `SOLIBRE_PATH_VIRTUAL_KERNEL` and
      `SOLIBRE_PATH_VIRTUAL_DEVICES`. It also holds `NewHandle` and
      `DeleteHandle`, the one place a handle is made with `new` and freed
      with `delete`. A handle's helper is declared there and defined in the
      file of its functions: `MakeContext` in `context.cc`, `MakeDevice` in
      `device.cc`, `LinkEntries` and `FirstEntry` in `list.cc`.
    - `context.cc`, `device.cc`, `enumerate.cc`, `list.cc` and `monitor.cc`
      turn each `std::expected` into `NULL` or a negative value with
      `errno`. As libudev does, `udev_unref` gives back the context while
      it is still referenced and `NULL` once freed, and `udev_device_unref`
      gives `NULL` always; a device's last unref frees it and drops its
      context and its parent. `udev_device_get_parent` gives the parent
      without a reference, and the parent is freed with the child unless
      the caller took a reference on it. `libudev.h` is made here with the
      functions of each file and finished in 4.6 with `libudev.map`.
      `monitor.cc` is the one file here that reaches an edge:
      `udev_monitor_new_from_netlink` opens the kernel's `NetlinkSource`
      (`sys/netlink.h`) and hands it to `MakeMonitor`, the internal seam
      that `handles.h` declares and the tests use to give a scripted
      source. Not chosen: a `device/` factory for the kernel's monitor, as
      the socket is one line of wiring and the seam is needed anyway.
  - Every `.cc` file has a test of the same name in the same layer's test
    kind ([Testing](#testing)); `.h` files without a `.cc` hold
    declarations and inline accessors only.
- **Build:** `build.mk` holds its settings (variables only: `UDEV_ABI_MAJOR`,
  `UDEV_LIB`, `UDEV_VERSION`, `UDEV_LINKS`), so the Makefile names no library
  file. Objects in `build/obj/udev/` with the target C++ flags,
  `-fPIC`, `-fvisibility=hidden`, `-MMD -MP` and `<solibre/paths.h>`.
  `-MMD` leaves out the sysroot's and libc++'s headers, so each object
  also depends on the toolchain's and `libcxx`'s digests and on a flags
  file, `build/obj/udev-flags`, installed only when changed. A stamp rule,
  on the objects, `libudev.map`, `libudev.h`, `build.mk` and `libcxx`'s digest, links `libudev.so.1` (soname `libudev.so.1`, the version
  script, `runpath_flags` of the runtime) into its `.new`, then
  `INSTALL_TO`. It writes `build/obj/udev/prefix/` (`include/libudev.h`,
  `lib/libudev.so`, and `lib/pkgconfig/libudev.pc` with `Version: 258`)
  and installs `build/obj/digests/udev`.

### gui-check: `src/commands/org.solibre.gui-check/`

- **Job:** R29 to R32, and R28's proof in the booted system.
- **Depends on:** `core/` on the standard library only; `sys/` on our
  libudev, libinput, xkbcommon, FreeType, HarfBuzz, the kernel's uinput
  interface, `<solibre/paths.h>` and `<solibre/identities.h>`.
- **Interface:**
  - `core/`:
    - `arguments.h`: `ParseArguments(std::span<const char *const>)` gives
      `std::expected<Command, UsageError>`, where `Command` is
      `std::variant<ListDevices, Shape, RunCases>` (R32), and
      `CheckUid(const Command &, unsigned uid)`, which gives R31's
      `needs uid 0` error for `RunCases` under any uid but 0 (Q1).
    - `values.h`: the plain values the core passes around: `CaseOutcome`,
      `InputDevice`, `Glyph`, `ListedDevice`, `HotplugReport`, `KeyEvent`,
      and what libinput reports as `InputEvent` (`DeviceAdded`,
      `DeviceRemoved`, `KeyEvent`, `Nothing`), so `report.h` and `checks.h`
      include no one another and the libinput edge only converts.
    - `lines.h`: `Escaped`, `DeviceLine`, `GlyphLine`, `CaseLine`,
      `LibinputMessageLine` (`DeviceLine` and it apply the output's
      escaping, so the `sys/` log handler only passes the message on),
      `IsEventDevice(sysname)` (`event` then digits), and
      `SortByEventNumber`, which compares the numbers as digit strings
      ([gui-check output](spec.md#gui-check-output)).
    - `checks.h`: `kTestKeyboardName`, `kThreadValue` (what the `c++
      runtime` thread sets), the conditions the waits of the libinput and
      hotplug cases end on (`IsTestKeyboardAdded`, `IsTestKeyboardRemoved`,
      `IsKeyReleased(event, key)`, `IsReceiving`, `HasAdded`, `HasRemoved`),
      so `cases.cc` only sequences them, and each [Cases](spec.md#cases) row's pass condition over
      plain values, such as `CheckKerning(std::span<const Glyph> av,
      std::span<const Glyph> a)`. Each returns `CaseOutcome`, which is
      `std::expected<void, std::string>` holding the failure reason.
    - `report.h`: the line format a child sends its parent, a device
      listing or a hotplug report, with `Format…` and `Parse…`.
    - `runner.h`: `struct Case { std::string_view name;
      std::function<CaseOutcome()> run; }`, and `RunCases(std::span<const
      Case>, LineSink)`, which writes one line per case and returns R31's
      status.
  - `sys/`:
    - `LibinputSession`: its `open_restricted` and `close_restricted`
      (R29), its log handler, which writes R29's line and counts
      error-priority messages (`LibinputMessageLine` does the escaping), and
      `Next(Deadline)`, which gives `DeviceAdded`, `DeviceRemoved`, a core
      `KeyEvent` or `Nothing`. `InitialDevices()` is the one place the
      initial devices are collected, sorted by event number: it reads until
      libinput is quiet for 300 ms, and `devices` and the `libinput lists
      devices` case both call it. Its `open_restricted` opens the devnode
      itself for now; display-core's seat helper will supply the descriptors
      later. The session is made by `Open()` and not moved, as libinput holds
      a pointer to it.
    - `UinputKeyboard`, which makes the test keyboard and destroys it in
      its destructor (R31).
    - `Face`: `Face::Load(path)`, which loads face 0 at 16 pixels per
      em and makes the HarfBuzz font from it with unhinted loads, and
      `Shape(text)` (R30), which gives core `Glyph`s from HarfBuzz's guesses
      of direction, script and language, and `RenderHasInk(character)`, which
      renders with `FT_LOAD_RENDER` and reports a non-zero pixel. `Load` fails with
      `<path>: <FreeType's error string>`. Each library handle is owned by a
      `std::unique_ptr` with its destroy function, in the order that frees
      the font, then the face, then the library.
    - `output.h`: `PrintLine` (standard output, flushed) and `PrintError`
      (standard error), which `commands.cc`, `cases.cc` and `main.cc` use
      instead of stdio, so the files outside `sys/` call no C function.
    - `Keymap`: `Keymap::Compile()` makes the context, the keymap (rules
      `evdev`, model `pc105`, layout `us` from the default paths) and the
      state, each owned by a `unique_ptr`; `LookUp(keycode)` gives the keysyms
      without and with Shift down.
    - `ChildProcess::Start(function)`: `fork` with one child-to-parent
      pipe. The child closes every descriptor above stderr but the pipe's
      write end (`close_range`, through the system call), then `setgroups`,
      `setgid` and `setuid` to `display`, and runs the function; it exits 2
      if it can't drop. Every read and wait has a `Deadline` of the
      timeout. A `Wait` that times out sends `SIGKILL`, reaps the child and
      clears its pid before it returns the error, and the destructor does
      the same, so no child outlives its object. Beside it, `CurrentUid()`
      gives the process's real uid.
    - `UdevProbe`: input event devices through our libudev, and the hotplug
      watcher, which restarts its deadline after each event it reports, so
      each of its waits has the timeout the parent's has.
  - `commands.cc`: the `devices` (R29) and `shape` (R30) commands over the
    `sys/` edges. `cases.cc`: the twelve cases in table order.
    `RunAllCases` owns the libinput session, a `std::expected<std::unique_ptr<
    LibinputSession>, std::string>` opened before the table and passed by
    reference to the three libinput cases, each of which fails with the
    reason when it didn't open. `InitialDevices()` skips the events of
    devices that came and went before it (the libudev cases' keyboard). `main.cc` only parses, passes `CurrentUid()` to
    `CheckUid` (R31), dispatches the `Command` to `commands.cc` or
    `cases.cc`, and maps each outcome to stderr and the exit status.
  - Font paths come from `paths.h` formats and `-D` macros for each font
    bundle's id and file, which the Makefile takes from the font fragments.
- **Build:** objects in `build/obj/gui-check/` (every `.cc` under the
  bundle, the core's included) with the target C++ flags, the include
  folders of the Links' prefixes, and a `-D` macro pair for each font
  bundle (`SOLIBRE_GUI_FONT_<font>_BUNDLE` and `_FILE`, from the fragment's
  `<font>_FONT_BUNDLE` and `<font>_CASE_FONT`). A stamp rule links
  `gui-check` against the library files of five bundles in
  `build/obj/bundles/` (our libudev, libinput, xkbcommon, FreeType and
  HarfBuzz) and libc++ by `-lc++`, with `runpath_flags` of the six, and
  `rpath-link` folders for libevdev and mtdev, which only libinput needs. It
  links into its `.new`, then `INSTALL_TO`; `GUICHECK_LINK_LIBS` is what
  follows the objects, so a test of the Makefile replaces the C++ runtime
  its stand-ins lack. Its objects depend on the six bundles' digests, the
  toolchain's digest, and a flags file (`build/obj/gui-check-flags`),
  installed only when changed, as our libudev's do. `_lint-gui-check` runs
  clang-tidy (the target's config, the objects' flags) and Cppcheck over
  gui-check's edges, for the audit: every source outside `core/`
  (`GUICHECK_EDGE_SOURCES`).

### Fonts: `src/<kind>/<font bundle>/build.mk` and `manifest.kdl`

- **Job:** R33, R35.
- **Interface:** each fragment sets `<BUNDLE>_FONT_FILES`, a list of
  `<vendor package>:<path in its src/>:<name in bundle>` words, the
  licences' new names included. The spike fills it from the release, so
  the list is the bundle's exact contents. One stamp rule per font bundle,
  on the fragment and each named package's `src/.get-version`, copies each
  file into `build/obj/bundles/<bundle>/` with `INSTALL_TO`, quoting every
  name in the shell. It installs `build/obj/digests/font-<bundle>`, the
  bundle's digest, which the image depends on.

### Build: the Makefile

- **Job:** R9, R13 to R15, R36, R39.
- **Interface and rules:**
  - Constants: each new bundle id, with its ABI major from its fragment;
    `font_bundle`, the `paths.mk` format turned into a bundle path, as
    `command_bundle` is; and `machine_settings_bundle`, the same from
    `SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE_BUNDLE_FMT`. The libinput and
    xkbcommon fragments build their quirks, override, config root, X
    locale root, extra and both extension paths from `library_bundle` and
    `machine_settings_bundle`, so no fragment spells out a hierarchy path.
  - `DOCKER`, which runs the compile step, gains `--network none` (R9).
  - Every new stamp rule names its work folder `build/obj/<component>/`:
    `toolchain`, `libcxx`, `libcxx-native`, `freetype`, `harfbuzz`,
    `libevdev`, `mtdev`, `udev`, `libinput`, `xkbcommon`,
    `xkeyboard-config`, `gui-check`, plus `fonts/`.
  - `stage_bundle` installs with `install -D`, so a list word may name a
    subfolder (`libinput/<name>.quirks`). `STAGE_EDITION` ends with `STAGE_GUI`, which
    stages:
    - each library bundle at `libraries/<bundle>/<abi>/`, from its list of
      files (libinput's includes its quirks files);
    - `gui-check`'s command bundle;
    - `fonts/` and each font bundle;
    - the `xkb` tree, synced with `rsync --chmod=D0755,F0644`.
  - `EDITION_INPUTS` adds every new bundle input, the `font-<bundle>`
    digests and the `xkb-data` digest.
  - The test-program mapping gains C++ kinds: `udev-core`, `udev-sys`,
    `udev-device`, `udev-api` and `gui-check-core`.
    `<bundle>-<layer>/test_<name>` is `src/<kind>/<bundle>/tests/<layer>/test_<name>.cc`,
    and its subject `src/<kind>/<bundle>/<layer>/<name>.cc`. A test links its
    layer and every layer below it. It is compiled with `TEST_CXX`
    (`clang++-18`), `TEST_CXXFLAGS` (`native-cxx.cfg`, `CXX_LANGUAGE`,
    `CXX_WARNINGS`, `-g` and `CXX_BUILD_FLAGS`: ASan and UBSan), and the C
    harness `tests/support/check.h`. Its objects depend on `libcxx-native`'s
    stamp. The programs are built twice, in two folders: `TEST_OBJ` with the
    sanitizers at `-O1` with frame pointers (`CXX_SANITIZE`) and no
    coverage, which `_c-tests` runs, and `TEST_OBJ-cov`
    with `--coverage` and no sanitizer, which `_c-tests` makes with a
    `$(MAKE) _cxx-coverage` of its own (`CXX_BUILD_FLAGS=--coverage`), so
    each build is incremental. `_c-tests` runs gcovr twice, over the C
    kinds' folders and over the C++ kinds' coverage folders with
    `--gcov-executable 'llvm-cov-18 gcov'`, both against the 80% branch
    floor of `gcovr.cfg`.
  - `_udev-imports` runs `scripts/check-udev-imports.sh`, which checks
    `nm -D -u libudev.so.1` against its allowlist
    ([Boundary rules](#boundary-rules)).

### Build environment: `Dockerfile`

- **Job:** R16.
- **Interface:** pinned `clang-tidy-18`, `llvm-18` (for `llvm-cov-18`),
  `cmake`, `ninja-build`, `pkgconf` and `unzip` join the main package
  `RUN`. `meson` comes from `docker/requirements.txt` with hashes, as
  xkbcommon 1.13 needs Meson 1.4 and Ubuntu's is 1.3.2. Each has a
  `tools.bats` case.

### Kernel configuration: `config/kernel.config`

- **Job:** R38: `CONFIG_INPUT_EVDEV=y`, `CONFIG_INPUT_UINPUT=y` and its
  prerequisite `CONFIG_INPUT_MISC=y`.

### Smoke test: `scripts/smoke-test.sh`

- **Job:** R41, Q4.
- **Interface:** a `gui|step_gui` entry before `powers off`, with
  `GUI_TIMEOUT=60`. It sends the row's command and keeps the output lines
  that begin `event`, `gui-check: `, `status `, `files `, `A [`,
  `empty [`, `bad [` or `usage: `. It passes only when the device line and
  the pointer line come first, then lines matching `GUI_LINES` exactly and
  in order (the row's patterns from the twelve `ok` lines to `status 2`),
  then `files 0`.

### Gates and tests: `scripts/check`, `scripts/audit`, `scripts/check-lines.sh`, configs, `tests/`

- **Job:** [Testing](#testing) and the [boundary rules](#boundary-rules)
  (Q1, Q2, Q3, Q5).
- **Interface:**
  - New config files: the C++ guide's `.clang-tidy` at the root, with
    `clang-analyzer-*` added and `HeaderFilterRegex` naming the two C++
    bundles; its `.clang-format` in `src/libraries/org.solibre.udev/`, with relative
    symlinks to it in the other three C++ folders (`src/libraries/org.solibre.udev/tests/`
    and the `src/` and `tests/` of `org.solibre.gui-check`); and
    `.opengrep/cpp.yaml`. `.opengrep/solibre.yaml` also covers `cpp`.
    `.jscpd.json` adds the `cpp` format, and `gcovr.cfg` adds our libudev
    and `gui-check`'s `core/`.
  - `Makefile` test kinds for the C++ (R46): `udev-core`, `udev-sys`,
    `udev-device`, `udev-api` and `gui-check-core`. A program of kind
    `<bundle>-<layer>` is `src/<kind>/<bundle>/tests/<layer>/test_<name>.cc`, linked with
    the `.cc` files of that layer and the layers below it, each object built
    once under `TEST_OBJ`. `TEST_CXX` (`clang++-18`) and `TEST_CXXFLAGS` (the
    native runtime's `native-cxx.cfg`, `CXX_LANGUAGE`, `CXX_WARNINGS`, `-g`
    and `CXX_BUILD_FLAGS`, ASan and UBSan, or `--coverage` for the coverage
    build; a link also takes `-stdlib=libc++`) are the
    C++ counterparts of `TEST_CC` and `TEST_CFLAGS`. Every object waits for
    `NATIVE_CXX_DEPS`, `libcxx-native`'s stamp and `native-cxx.cfg`,
    `<solibre/paths.h>`, its program's flags file and the headers its `.d`
    file lists (`-MMD -MP`). The pruning of stale objects runs before any
    compile (`PRUNE_BEFORE_BUILD`, which the audit sets empty). `_c-tests` reads the C
    programs' coverage with GCC's `gcov` and, in a second `gcovr` run, the
    C++ programs' with `llvm-cov-18 gcov`, as Clang's notes differ. UBSan's
    checks are branches no test takes, so the C++ programs gcovr reads are a
    second build of them in `TEST_OBJ-cov`, with `--coverage -O1` and no
    sanitizer (`CXX_COVERAGE`); the sanitizer build runs every one of them
    as well. The C report has the 80% branch floor of `gcovr.cfg`, the C++
    one `CXX_BRANCH_FLOOR`, 79%: `-O1` adds the compiler's branches.
  - `check-lines.sh` changes:
    - `build-steps` gains the new work folders;
    - `fetch` gains `unzip`;
    - new rules: `cxx-core-include` (an angle include that isn't a bare
      standard name or `<fnmatch.h>`, or a quoted one with a folder),
      `cxx-system-include` (an angle include with a `/` or `.h`, other
      than `<solibre/…>`), `device-include`, `api-include` (quoted
      includes naming those folders) and `udev-path-io` (calls of `open`,
      `fopen`, `opendir`, `readlink`, `stat`, `lstat`, `access` or
      `realpath`, and includes of `<filesystem>` or `<fstream>`).
  - `scripts/check`:
    - its `Guides:` lines name `languages/C++`, and its `# No guide`
      lines add `*.quirks` and `libudev.map`;
    - C file lists leave out the C++ folders;
    - new checks: `c++ format`, `c++ lint` (clang-tidy with
      `_print-cxx-flags`), `c++ static analysis` (Cppcheck), Flawfinder
      over the C++ files too, and the new `check-lines.sh` rules;
    - `dev_obj` mounts the vendor volumes read-only for the native
      runtime, so the gate needs one `make vendor` first, and gives its
      container `CAP_NET_ADMIN`, which `test_netlink` needs to send to a
      uevent socket's port (the container's own network namespace is
      its scope);
  - `scripts/audit`:
    - its `Guides:` and `# No guide` lines change as the gate's do;
    - `c++ edges` runs clang-tidy and Cppcheck over `gui-check`'s edges, with
      the target flags and the include folders `make build` made (the
      Makefile's `_lint-gui-check`), in a container with the build and vendor
      volumes. The split is stated once, by layout: everything under
      `src/commands/org.solibre.gui-check/` outside `core/` is an edge, as `gcovr.cfg`
      has it. The gate leaves the edges out of its own lint and analysis
      (`cxx_host_sources`), as it cannot see the libraries' headers; their
      format and risky functions are still checked there;
    - `udev imports` runs `_udev-imports`;
    - `udev tests as display` runs each `udev-*` test program, as the gate
      built it (its `gate-<id>` folder), as `display` with `--cap-drop ALL`
      and a read-only checkout and build volume, giving each program a
      folder of its own to write in and `GCOV_PREFIX` in another (Q3). The
      unreadable files of the R25 cases have no permission for anyone, so
      the cases refuse the non-root identity that owns them as they refuse
      nobody; `test_netlink`'s cases that send skip for a process that
      cannot send, which only root with `CAP_NET_ADMIN` can, and fail for
      root that cannot;
    - `c mutation tests` passes `TEST_CXX` with Mull's plugin
      (`MULL_CXX`), and its containers mount the vendor volumes and keep
      `CAP_NET_ADMIN` with the capabilities they already keep;
    - `amd64 tools` adds `toolchain.bats`.

### Documents

- **Job:** R43 to R45, edited by the builder in the commit of the part each
  describes:
  - the README's layout lines;
  - gui.md's "For the specs to settle" bullet, and the `gui-toolchain`
    row's spike column, which becomes "libc++ on musl";
  - console-shell's Edition layout and Smoke test, with a change log row
    naming gui-toolchain R45.

## Boundary types

- **Makefile to the builds:** Clang config files, the Meson cross file,
  `-D` options, CMake cache variables and `PKG_CONFIG_LIBDIR`. **To our
  C++:** bundle ids and font files as `-D` macros, and hierarchy paths and
  identities from the generated headers.
- **Kernel to our libudev:** sysfs file bytes and link targets, turned
  into `Properties`, `Capabilities` and relative paths in the core;
  netlink bytes, turned into a `Datagram` in `NetlinkSource` and into an
  `Uevent` in the core.
- **Inside our libudev:** relative paths and `std::expected<T, int>`
  errnos between layers; `Device` values from `device/` to `api/`.
- **C callers to our libudev:** opaque handles and C strings, whose storage
  belongs to the handle that returned them. `api/` converts every value at
  this boundary.
- **Libraries to `gui-check`:** libinput events, HarfBuzz positions, FreeType
  bitmaps and xkbcommon keysyms, each turned into a core value in its
  `sys/` edge. **Child to parent:** `report.h` lines over a pipe.
  **`gui-check` to the smoke test:** its stdout lines and exit status.

## Flows

- **`make vendor`:** sixteen more `get.sh` runs, archives by suffix,
  Noto Color Emoji with `--files` (R7, R8).
- **`make build`**, offline (R9):
  1. paths, identities, the kernel, the kernel headers and musl;
  2. `toolchain`, then `libcxx` (R5);
  3. side by side: `freetype`, `libevdev`, `mtdev`, `xkbcommon`,
     `xkeyboard-config` and `udev`; then `harfbuzz` after `freetype`;
     then `libinput` after `udev`, `libevdev` and `mtdev` (R11, R12);
  4. `gui-check`; the font, licence, quirks and manifest copies;
  5. the edition image when a bundle file or digest changed (R15, R36),
     then the disk.

  A no-change build runs only the settings files' comparisons (R13).
- **The gate's tests:** `libcxx-native` the first time and after its inputs
  change (R46), then the C and C++ test programs and both gcovr runs (Q1).
- **`gui-check`** (booted, uid 0): parse (R32), then one of:
  - `devices` (R29): a session, then the sorted device lines;
  - `shape` (R30): load the face, shape, print the glyph lines;
  - the cases (R31): the runner over the table, each child as `display`,
    each keyboard destroyed with its case's scope.
- **libinput on our libudev** (R28): `udev_new`, then libinput's enumerate
  scan → `device/ScanDevices` → `LoadDevice` (R18 to R22). After that,
  each monitor fd wakeup → `Monitor::Receive` → `AcceptUevent` and the
  filters → `LoadDevice` with R21's properties (R23, R24).
  `open_restricted` opens the devnode (R26).

## State and concurrency

- **Our libudev:** each object is used from one thread at a time, as
  systemd's libudev documents. Reference counts are plain integers in the
  handles, and only `api/` changes them (R27). A device owns its parent and
  its strings; a list entry belongs to its enumerator. The monitor owns its
  socket, and `Sysfs` owns its root descriptor. Both close in their
  destructors.
- **gui-check:** single-threaded. The `c++ runtime` case's thread is joined
  before any later case forks. Each child holds only what it inherited, and
  the parent waits for it within the timeout. `UinputKeyboard` and
  `LibinputSession` release their descriptors in their destructors.
- **Build:** each work folder, stamp and digest belongs to its rule alone,
  so `-j` runs the independent components side by side. Each Ninja run
  takes its default parallelism, so concurrent library builds oversubscribe
  the cores briefly. The spike measures the cost. Vendor sources are
  read-only in every run but `_vendor`.

## Errors

- **Our libudev:** inner layers return `std::expected<T, int>` holding an
  errno. `api/` turns them into libudev's `NULL` or negative return with
  `errno` set, and prints nothing (R17). Allocation failure ends the process,
  as libc++ does without exceptions; no function reports `ENOMEM` for it.
- **gui-check:** edges return `std::expected` with a reason. The runner
  prints R31's case lines, and `main` prints R29, R30 and R32's stderr
  lines and returns their statuses.
- **Build and fetch:** the failing tool's message. Partial outputs are
  removed and the stamp is touched only after success; `fetch-release.sh`
  errors are as now.

## Dependencies

- **LLVM libc++ and libc++abi 18.1** (Apache-2.0 with LLVM exception): the
  runtime (R5), vendored.
- **FreeType, HarfBuzz, libevdev, mtdev, libinput, libxkbcommon,
  xkeyboard-config:** gui.md's input and text libraries, and the keymap
  data, vendored and pristine.
- **Inter, Noto Sans with four scripts, Noto Color Emoji, JetBrains Mono**
  (OFL): the font bundles.
- **GCC's `libgcc`** (GPL with the runtime library exception), from the
  image's cross GCC: compiler support routines, linked statically.
- **Build tools:** CMake and Ninja for libc++, Meson for the libraries,
  pkgconf, unzip; clang-tidy and llvm-cov for the C++ gates.
- **Guides:** none beyond the brief's. The `.clang-format`, `.clang-tidy`,
  font lists, `libudev.map` and fixtures have no guide (Q5).

## Testing

- **Gate:**
  - **libudev core:**
    - `test_uevent` (file and message parsing, each R24 drop);
    - `test_input_id`, against
      `src/libraries/org.solibre.udev/tests/fixtures/input-id/*.txt`: one per device R21
      names, holding its capability files and its expected properties,
      with their provenance;
    - `test_syspath`: the alias, `..`, link chains and loops, escapes;
    - `test_match`: R22's kinds, R23's devtype;
    - `test_properties`: R19, R20.
  - **libudev sys:**
    - `test_sysfs`, against fake trees in `TESTDIR`: relative-only access
      and `O_NOFOLLOW`;
    - `test_netlink`: a second `NETLINK_KOBJECT_UEVENT` socket sending to
      the first's port id shows a non-zero sender; truncation; `EAGAIN`.
  - **libudev device:** `test_device`, `test_scan` and `test_monitor`,
    over fake trees and a scripted `UeventSource`. They cover R18 to R25,
    and R25's `EACCES` from a child dropped to `display` when the test
    runs as root.
  - **libudev api:** `test_context`, `test_device`, `test_enumerate`,
    `test_list` and `test_monitor` (kind `udev-api`), through `libudev.h`
    with `MakeContext` over fake trees: R27's counts and frees, list
    entries' names, values and order, `errno` for R18 and R23, and a real
    socket's `EAGAIN`.
  - Each test above is named after its subject, the `.cc` file of that
    name in its layer, so Mull finds a subject for every one.
  - **gui-check core:** `test_arguments` (R32's usage error, R31's
    `CheckUid` for uid 0 and others), `test_lines`, `test_checks`,
    `test_report` and `test_runner` (lines, order, status).
  - **Bats:**
    - `fetch_release.bats`: zip and tar with one top folder and without,
      `--files`, and a bad hash for a single file;
    - `check_lines.bats`: each new rule;
    - `smoke_test.bats`: `gui` passing, failing and skipping;
    - `make_noop_build.bats`: stand-ins showing a comment edit in our
      libudev relinks it and rebuilds neither `libinput` nor the image;
    - `udev_header.bats`: `libudev.h` under C99 with `-Werror`, and its
      symbols unmangled from C++;
    - `manifests.bats`, which already covers every `manifest.kdl`.
- **Audit**, after `build`:
  - `edition_image.bats`:
    - R33 to R37: the listing, modes, copies, the quirks, and the `xkb`
      tree against xkeyboard-config's install with links followed;
    - R40, with `readelf`: interpreter, `NEEDED`, `RUNPATH` exactly the
      folders the `NEEDED` entries need, no `RPATH`;
    - R3, with `nm -D`, on `libudev.so.1` and `gui-check`;
    - R12, with `strings`;
    - R10: `strings` of every new ELF file against
      [Unix paths](spec.md#unix-paths), and `readelf -d` showing no build
      path in any `RPATH` or `RUNPATH`; the `.dynstr` text and `__FILE__`
      source paths R10 allows aren't checked;
    - R17: the exports equal `libudev.map`'s names and `libinput.so.10`'s
      `udev_` imports.
  - `component_rebuilds.bats`: each pin with `-W`, and each fragment,
    source and copied file probed, against R14's dependents. The new
    settings files are given with `-o`. The native runtime is probed
    through its goal (R13, R14).
  - `toolchain.bats` (R42, R46), compiling small programs:
    - R2: each forbidden construct fails to compile;
    - R3: `nm` on the built files;
    - R4: `SIGABRT` and `SIGILL` run through `libc.so`, in the amd64
      image only;
    - natively, without sanitizers: R2, R3, and R4 with the
      architecture's trap signal, skipped where the native runtime's
      architecture isn't the container's.
  - `tools.bats`, the smoke test, `udev imports`, `c++ edges`,
    `udev tests as display`, Mull's 80% over every C++ test program
    against its subject, jscpd and lizard over the C++.
- **Not natively tested:** `gui-check`'s edges, everything outside `core/`.
  They need the target libraries, so the smoke test proves them, and
  `gcovr.cfg` leaves them out, as it leaves out the init's edges that can't
  run in the gate; `gui-check`'s core stays under the floor. This is the
  user's decision (Q1). Not chosen: native builds of FreeType, HarfBuzz and
  xkbcommon so those edges get native tests, three more builds that still
  leave libinput and uinput untestable in a container. The kernel's own
  uevents are proven only in the booted system (Q3).
- **By hand:** `make run`, with `gui-check devices` and `gui-check shape`
  in the serial shell.
- **To prove in the spike:**
  - **libc++ on musl:**
    - `runtimes/` builds with Clang 18, exceptions and RTTI off in
      libc++abi, the ABI library merged into `libc++.so.1`, and fast
      hardening as the default;
    - the driver finds musl's crt files, `libgcc.a` and
      `crtbeginS.o`/`crtendS.o` in the sysroot;
    - there is no `libgcc_s` `NEEDED` and no unwinder symbol (R3, R40);
    - `--ld-path` to binutils' `ld` and `--dynamic-linker` work on both
      architectures;
    - Clang warns of no unused config-file argument under `-Werror`.
  - **The native runtime:** it builds on glibc for arm64 and amd64; ASan
    and UBSan programs link and run against it; Mull's plugin compiles
    against it; gcovr reads Clang's notes through `llvm-cov-18 gcov`.
  - **Our libudev under libinput, unmodified:**
    - the real `nm` list and any missing declaration in `libudev.h`;
    - libinput's Meson accepting our `libudev.pc`, and its `udev-dir`
      option avoiding `udev.pc`;
    - DMI quirks through the `/sys/` alias;
    - the uinput keyboard's hotplug reaching a monitor as `display`
      (group 1 as non-root);
    - libinput refusing q35's `PC Speaker`.
  - **R21's fixtures:** capabilities from QEMU's devices and libinput's
    `test/litest-device-*.c`. Expected properties come from systemd 258's
    `udevadm test-builtin input_id` where it can run, otherwise from its
    rules.
  - **Meson:**
    - Ubuntu's version against each pin;
    - libinput's absolute data and settings directories outside the
      prefix, with an install that writes nothing outside `build/obj`;
    - link-argument `RUNPATH` kept by `meson install`;
    - whether libinput has a `tools` option (else the spec's row
      changes);
    - xkeyboard-config's install layout, its `xkb-base` and its
      symlinks;
    - whether HarfBuzz needs `libc++.so.1`;
    - every component rebuilding byte-identical (R15).
  - **Fetching:** the archives' layouts and the top-folder rule; each font
    file's name; names with `[`, `]` and `,` through the copy rules and
    staging; `.tar.bz2` and `.zip` handled in the image; the time to
    extract and record `llvm-project` (about 150,000 files).
  - **Paths and cases:**
    - `strings` of every built ELF file, completing
      [Unix paths](spec.md#unix-paths) (R10);
    - the glyph counts and clusters of the three `harfbuzz` cases with the
      pinned fonts;
    - QEMU's device names and the pointer device's line;
    - `/virtual/devices/uinput`.
  - **Gates and timing:**
    - `make -n` naming dependents through a digest file that follows its
      stamp, for `component_rebuilds.bats`;
    - `tests/support/check.h` clean under clang-tidy as C++;
    - netlink sockets in the gate's container and the audit's
      capability-dropped one;
    - the first gate run's native runtime build, and Q4.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Toolchain, Our libudev, gui-check, Gates and tests (`edition_image.bats`) |
| R2 | Toolchain (`CXX_LANGUAGE`), Gates and tests (`toolchain.bats`) |
| R3 | Toolchain, C++ runtime, Gates and tests (`toolchain.bats`, `edition_image.bats`) |
| R4 | C++ runtime (fast hardening default), Gates and tests (`toolchain.bats`) |
| R5 | C++ runtime (`libcxx`) |
| R6 | Toolchain, Vendored libraries |
| R7 | Fetching |
| R8 | Fetching, Gates and tests (`fetch_release.bats`) |
| R9 | Build (`--network none`, read-only volumes) |
| R10 | Vendored libraries, C++ runtime, Gates and tests (`edition_image.bats`), spike |
| R11 | Vendored libraries |
| R12 | Vendored libraries (libinput, xkbcommon), Gates and tests (`edition_image.bats`) |
| R13 | Build, Gates and tests (`build-steps`, `make_noop_build.bats`, `component_rebuilds.bats`, audit) |
| R14 | Build (digests, settings files), Vendored libraries, C++ runtime, Fonts, Gates and tests (`component_rebuilds.bats`) |
| R15 | Build (`INSTALL_TO`, digests), Gates and tests (`make_noop_build.bats`) |
| R16 | Build environment, Gates and tests (`tools.bats`) |
| R17 | Our libudev (`libudev.h`, `libudev.map`, `api/`), Gates and tests (`_udev-imports`, `udev_header.bats`, `edition_image.bats`) |
| R18 | Our libudev (`core/syspath`, `device/`), Gates and tests |
| R19 | Our libudev (`core/properties`) |
| R20 | Our libudev (`core/properties`, `core/uevent`, `device/`) |
| R21 | Our libudev (`core/input_id`), Gates and tests (fixtures) |
| R22 | Our libudev (`core/match`, `device/ScanDevices`) |
| R23 | Our libudev (`device/Monitor`, `sys/NetlinkSource`, `api/monitor`) |
| R24 | Our libudev (`core/uevent`) |
| R25 | Our libudev (`sys/Sysfs`, `device/`), Gates and tests (`udev tests as display`) |
| R26 | Our libudev (`sys/Sysfs`), gui-check (`LibinputSession`), Boundary rules (`udev-path-io`) |
| R27 | Our libudev (`api/handles`) |
| R28 | Vendored libraries (libinput), Our libudev, gui-check (`cases.cc`), Smoke test |
| R29 | gui-check (`LibinputSession`, `lines`, `commands.cc`) |
| R30 | gui-check (`Shaper`, `lines`, `commands.cc`) |
| R31 | gui-check (`runner`, `cases.cc`, `ChildProcess`, `CurrentUid`, `UinputKeyboard`) |
| R32 | gui-check (`arguments`) |
| R33 | Fonts, Gates and tests (`edition_image.bats`) |
| R34 | Vendored libraries, C++ runtime (licence copies), Gates and tests (`edition_image.bats`) |
| R35 | Vendored libraries, Fonts, Our libudev, gui-check (`manifest.kdl`), Gates and tests (`manifests.bats`) |
| R36 | Build (`STAGE_GUI`, called by `STAGE_EDITION`), Gates and tests (`edition_image.bats`) |
| R37 | Vendored libraries (quirks, xkeyboard-config), Gates and tests (`edition_image.bats`) |
| R38 | Kernel configuration |
| R39 | Build, Smoke test |
| R40 | Toolchain (`TARGET_LDFLAGS`, `runpath_flags`), Gates and tests (`edition_image.bats`) |
| R41 | Smoke test, Gates and tests (`smoke_test.bats`) |
| R42 | Gates and tests (`edition_image.bats`, `toolchain.bats`) |
| R43 | Documents |
| R44 | Documents |
| R45 | Documents |
| R46 | C++ runtime (`libcxx-native`), Build (C++ test kinds), Gates and tests (`toolchain.bats`, `component_rebuilds.bats`) |
| Q1 | Gates and tests (gcovr, Mull, sanitizers) |
| Q2 | Gates and tests (both scripts, configs) |
| Q3 | Our libudev tests, Gates and tests (`udev tests as display`) |
| Q4 | Smoke test |
| Q5 | Gates and tests (`# No guide` lines, linters) |

## Boundary rules

Each is checked in `scripts/check` unless it says otherwise.

- The earlier rules stand:
  - the init core's includes;
  - `STEP_LIBC_FNS`;
  - the `fetch` rule, now with `unzip`;
  - the make fragments set variables only, a `check_lines.bats` case, now
    over `src/*/*/*.mk`;
  - no string literal under `src/*/org.solibre.*/` begins with `/`, now
    over C++ too, with only R18's `/sys/` alias suppressed.
- The two C++ cores, `src/libraries/org.solibre.udev/core/` and
  `src/commands/org.solibre.gui-check/core/`, include only standard headers, plus
  `<fnmatch.h>` and their own headers: `check-lines.sh cxx-core-include`.
  So they include no system, kernel or library header and make no system
  call.
- Only `sys/` includes system, kernel or third-party headers: `check-lines.sh
  cxx-system-include` over our libudev's `device/` and `api/` and
  `gui-check`'s files outside `core/` and `sys/` (`gui_check_top_files`),
  whatever they are called.
- Our libudev's layers include only those below them: `sys-include` over
  `core/`; `device-include` over `core/` and `sys/`; `api-include` over
  `core/`, `sys/` and `device/`. `gui-check`'s core includes no `sys/`
  header: `sys-include`.
- Our libudev opens files only beneath its root descriptor (R26):
  `check-lines.sh udev-path-io` over `src/libraries/org.solibre.udev/`.
- `libudev.so.1` exports exactly `libudev.map`'s names (R17):
  `edition_image.bats` (audit). It imports only the libc functions its
  edges need, libc++'s and `operator new`'s and `delete`'s symbols, and
  `fnmatch`. It imports no stdio, `write`, `exit` or `abort`, so it prints
  and exits nothing (R17), except through libc++'s
  `std::__libcpp_verbose_abort`, the one allowed import that prints, taken
  only as R4 ends the process: `_udev-imports` (audit), whose script checks
  only this allowlist.
- A library links only the bundles of its Links row: the build, through
  `PKG_CONFIG_LIBDIR`, and `edition_image.bats` (R40).
- No build step writes under `vendor/*/*/src`, and the compile step runs
  offline (R9): read-only volumes and `--network none`.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-11 | Build | Meson comes from `docker/requirements.txt` (xkbcommon 1.13 needs 1.4). The edition stages fonts and library bundles by `STAGE_GUI`. | spike |
| 2026-11-11 | Fetching, Build, Build environment, Kernel configuration | The body states the spike's settled facts: mtdev is unsigned; `STAGE_GUI`, called by `STAGE_EDITION`, stages the GUI bundles; Meson comes from `docker/requirements.txt`; R38's three options. | architecture-reviewer 2 (design-3) |
| 2026-11-11 | Toolchain, C++ runtime, Vendored libraries | Proven: Clang's `--gcc-install-dir` must name a folder holding `crtbegin.o` (copied with `crtbeginS.o`, `crtendS.o`, `libgcc.a`, `libgcc_eh.a`) or the driver finds the host's glibc headers; libc++ needs `LIBCXXABI_HAS_GCC_S_LIB`, `LIBCXX_HAS_ATOMIC_LIB` and the `pthread`/`rt` options off and `LIBCXXABI_HAS_CXA_THREAD_ATEXIT_IMPL` off; `-Wl,-rpath-link` of what a linked library needs is separate from `RUNPATH`; mtdev's libtool needs a GNU host triple and the ld and flags in `CC`; libinput's C++ header check links with `-nostdlib++`. | spike |
| 2026-11-11 | Toolchain | The three settings files are in `build/obj/settings/`, not the toolchain's work folder; the toolchain digest covers `TARGET_LDFLAGS`. | rebuild: the install of a FORCE file in a work folder looked like a build step to R13's rule. |
| 2026-11-11 | Toolchain, C++ runtime | The toolchain digest covers `TARGET_LDFLAGS`; libcxx's settings file holds its CMake flags. | bug-reviewer 2 (spike-1): a link-flag edit left `libudev.so.1`, `gui-check` and libc++ stale. |
| 2026-11-11 | Toolchain | `_print-target-link-flags` prints the link flags a target program gets, so the toolchain bats file links its programs as the build does. | rebuild: toolchain.bats |
| 2026-11-11 | Vendored libraries | libinput's `--libdir` is its bundle folder; every Meson library installs through `--destdir`, so no fragment names a build path; the template derives each library's bundle, prefix, digest, path and file list from its fragment, with no other map, and libc++'s licence uses the same copy rule. | spec-reviewer 6, architecture-reviewer 7 and 8 (spike-1) |
| 2026-11-11 | Vendored libraries | Each library's prefix is its one installed tree: the recipe moves `stage<prefix>` from `--destdir` into it, so its `.pc` files name it, and dependents' `PKG_CONFIG_LIBDIR`, the digest, `gui-check`'s includes and the library copy read it; only libinput's library is read from the staged tree, under its `LIBINPUT_LIBDIR`. | architecture-reviewer 1 (design-3): with `--destdir` the prefixes were empty, so HarfBuzz couldn't find FreeType nor libinput libevdev. |
| 2026-11-11 | Build | The xkbcommon fragment builds both extension paths from `machine_settings_bundle`. | spec-reviewer 1 (spec-6) |
| 2026-11-11 | Gates and tests | The spike has native tests for libudev's `input_id`, `syspath`, `uevent` and gui-check's `arguments` (`scripts/run-cxx-tests.sh`) but not the test kinds, gcovr/Mull wiring, bats files, `scripts/check` or `scripts/audit` changes. | spike: left to the rebuild |
| 2026-11-11 | Gates and tests | The `Makefile` gains the C++ test kinds, `TEST_CXX` and `TEST_CXXFLAGS`; `_c-tests` reads the C++ coverage in a run of its own through `llvm-cov-18 gcov`. | rebuild 3.2 |
| 2026-11-12 | Gates and tests | The C++ test programs are built twice: with ASan and UBSan in `TEST_OBJ` (run, no coverage), and with `--coverage` and no sanitizer in `TEST_OBJ-cov` (`_cxx-coverage`, made by `_c-tests`), each incremental; gcovr keeps the 80% branch floor for C++ as for C, with no line floor in its place. | rebuild 4: the user rejected the line floor of 3.2, as UBSan's untaken checks made the branch count measure the sanitizer (62% against 96%); measured on the coverage build, the C++ branches are 89% |
| 2026-11-11 | Our libudev | `Capabilities` holds the device's bus type, as the pointing-stick rule for a mouse on the I2C bus needs it. | rebuild 3.3: systemd 258's `input_id` decision order |
| 2026-11-11 | Our libudev | The parent subsystem-and-devtype test is in `core/match`; `LoadParent` takes no filter. | architecture-reviewer 2 (spike-1) |
| 2026-11-11 | Our libudev | `ResolveSyspath` leaves a missing entry to the device layer; `core/syspath` holds `SplitPath`, `JoinPath` and `LastComponent`, and `core/properties` `SplitDevnum`. | architecture-reviewer 3 (spike-1) |
| 2026-11-11 | Our libudev | `Sysfs` also has `Exists`, for the device layer's check that a folder is there. | rebuild 3.6 |
| 2026-11-11 | Gates and tests | The gate's `dev_obj` container and the audit's read-only containers keep `CAP_NET_ADMIN`. | rebuild 3.7: the kernel refuses a send to another socket's port without it, measured in a default container (EPERM) |
| 2026-11-12 | Our libudev | `Device` is a struct of public fields, not a class; `LoadDevice` gives `ENODEV` for any resolved path outside `devices/` (a module, a bus driver, the root), not only for a folder with no `uevent` file. | rebuild 4.1; spike-1 spec-reviewer 10 |
| 2026-11-12 | Our libudev | `device/device` also has `DeviceFromEvent`, which the monitor uses: it builds a device from a kernel event, with R21's properties unless the event is a `remove`. | rebuild 4.3 |
| 2026-11-12 | Our libudev | `api/handles.h` holds `NewHandle` and `DeleteHandle`; each handle helper is defined in the file of its functions; `udev_device_unref` gives `NULL` always and `udev_unref` the context while referenced, as the Ubuntu libudev does (measured with a small C program against libudev.so.1). The C++ test programs take `-I$(OBJ)/include` and wait for `paths.h`; the gate's lint and analysis include it; the include cleaner ignores `<sys/types.h>` for `dev_t`. | rebuild 4.4; spike-1 architecture-reviewer 4 |
| 2026-11-12 | Our libudev | `udev_enumerate` and `udev_monitor` are not reference counted, as no `_ref` is exported for them: their one `unref` frees them and drops their context. `udev_monitor_new_from_netlink` takes `"udev"` and `"kernel"` and reads the kernel's socket for both. | rebuild 4.5 |
| 2026-11-12 | Our libudev, Build | libudev's link takes the target driver and its config alone, not the language and warning flags (`-Werror` would fail a link flag the link does not use); `UDEV_LINK_LIBS` (`-nostdlib++ -lc++`) is what follows the objects, which `make_noop_build.bats` overrides because its stand-in runtime has nothing to link; `libudev.h` and `libudev.map` are prerequisites of the link and `_udev` is in `_compile`. | rebuild 4.6 |
| 2026-11-12 | Our libudev | `src/libraries/org.solibre.udev/build.mk` holds the library's name, ABI major, version and Links, so the Makefile names no library file (`make_toolchain.bats`). | rebuild 4.6 |
| 2026-11-11 | Boundary rules | `_udev-imports` allows `std::__libcpp_verbose_abort` and checks only the import allowlist. | spec-reviewer 11 (spike-1) |
| 2026-11-12 | Gates and tests | `udev tests as display` runs the gate's programs in a container with no capability, so `test_netlink` skips the cases that send (the kernel lets only root with `CAP_NET_ADMIN` send to a port) unless it is root, and the R25 cases' unreadable files have mode 0. | rebuild 4.8: the programs failed as `display` before |
| 2026-11-12 | Vendored libraries | libinput is built by the template after mtdev, which it links, and our libudev's section comes before the libraries; `<ID>_BUILT` (the staged `<ID>_LIBDIR` folder or the prefix's `lib`) and `<ID>_LIBFLAG` are derived once in `library_common`, and `<ID>_LINK_ONLY` adds `-rpath-link` only; each `quirks/*.quirks` of the source has a copy rule. | rebuild 4.9; spike-2 spec-reviewer 1, architecture-reviewer 1 |
| 2026-11-12 | Vendored libraries | Every library's digest is the hash of its prefix's `include` and `lib` and of its `$(<ID>_FILE)`, so it does not depend on where `--libdir` points; libinput's library, outside its prefix, changes its digest. | rebuild 4.10; spike-2 spec-reviewer 1 |
| 2026-11-12 | gui-check | The core's value types are in `values.h`; `lines.h` gains `IsEventDevice`, and the sort compares event numbers as digit strings. | rebuild 5.2: spike-1 architecture-reviewer 12 and 13 |
| 2026-11-12 | gui-check | `lines.h` escapes device names and libinput's messages. | security-reviewer 1 (spike-1) |
| 2026-11-12 | gui-check | `checks.h` holds `kTestKeyboardName` and `kThreadValue`; `CheckArabic` judges the isolated letter's glyph count before the word's; `CheckKeys` needs the release after the press. | rebuild 5.4: spike-1 architecture-reviewer 12, bug-reviewer 7 |
| 2026-11-12 | Build | `STAGE_GUI`, the last line of `STAGE_EDITION`, stages each library bundle from its file list; libinput's list gains its quirks files; `EDITION_INPUTS` follows the lists. | rebuild 5.6: spike-1 spec-reviewer 3 |
| 2026-11-12 | Build | `STAGE_GUI` stages `fonts/` and each font bundle from its `*_FONT_FILES` list (the staging quotes every name), and the `xkb` tree with `rsync --chmod=D0755,F0644`; `EDITION_INPUTS` adds the `font-<bundle>` digests, the font manifests and the `xkb-data` digest. | rebuild 5.7: spike-1 architecture-reviewer 9, bug-reviewer 5 |
| 2026-11-12 | Gates and tests | R10's check is `readelf -d` on `RPATH` and `RUNPATH`; the `.dynstr` text isn't checked. | spec-reviewer 1, architecture-reviewer 1 (spike-1); the user's answer |
| 2026-11-12 | Gates and tests | R10's check leaves out the `__FILE__` source paths R10 now allows. | spec-reviewer 1 (spike-1); the user's answer |
| 2026-11-12 | gui-check | `Shaper` is `Face` (`Face::Load`, `Shape`), its handles owned by `unique_ptr`s with their destroy functions; `sys/output.h` holds `PrintLine` and `PrintError`, so the files outside `sys/` use no C function; `CurrentUid()` is in `sys/child_process.h`. | rebuild 6.2: architecture and idioms of the edges; the lint of the edges |
| 2026-11-12 | Gates and tests, Build | gui-check's core/edge split is stated once, by layout: every source outside `core/` is an edge. `GUICHECK_EDGE_SOURCES` filters `core/` out of the sources; the gate's `cxx_host_sources` excludes `src/commands/org.solibre.gui-check/` and adds back its `core/`; `cxx-system-include` covers `gui_check_top_files`. A new top-level file is linted with the target flags and held to the system-header rule with no list to edit. `CXX_TARGET_FILES` is gone. | rebuild review 1: architecture-reviewer 1, cleanliness-reviewer 4 |
| 2026-11-12 | gui-check | The libinput event variant is in `values.h` and the wait conditions in `checks.h` (tested natively); the `libinput sees hotplug` wait ends on the release of key 30, not of any key; `Escaped` is in `lines.h` and the hotplug report's parent name and the failure reason quoting it are escaped; `sys/errno_text.h` holds the one `DescribeErrno`; `UinputKeyboard`, `LibinputSession` and `Face` are made by `std::make_unique` through a private passkey, not `new`. | rebuild review 1: architecture-reviewer 2, bug-reviewer 4, security-reviewer 1, idioms-reviewer 1 and 4 |
| 2026-11-12 | Our libudev | `api/monitor.cc` opens the kernel's `NetlinkSource` itself, and `MakeMonitor` is the internal seam for a scripted source; the design records it rather than adding a `device/` factory. | rebuild review 1: architecture-reviewer 6 |
| 2026-11-12 | Build | `CXX_BUNDLE_<kind>` beside `CXX_LAYERS_<kind>` names a C++ test kind's bundle; the bundle ids sit with the other bundle constants; `LIBCXX_DIGEST` is set beside libc++'s other bundle facts and named wherever libc++'s digest is a prerequisite. | rebuild review 1: architecture-reviewer 3, 5 |
| 2026-11-12 | Gates and tests | A C++ test object takes `-MMD -MP` and waits for the headers its `.d` file lists, not for every header of its bundle; the pruning keeps the `.d` files of the objects it keeps and runs before any compile (every object waits for its program's flags file, which waits for it), so the gate builds the tests in parallel (the audit's Mull build, one program at a time in a folder of its own, sets `PRUNE_BEFORE_BUILD` empty and prunes none); clang-tidy runs one process per file, in parallel. `.clang-tidy` and `.clang-format` are on both scripts' `# No guide` lines (Q5). | rebuild review 1: performance-reviewer, spec-reviewer 8 |
| 2026-11-12 | Build, Gates and tests | gui-check's link takes `GUICHECK_LINK_LIBS`; `_lint-gui-check` lints its target-library files with its objects' flags; the gate lints and analyses `cxx_host_sources` (all C++ but gui-check's `sys/`, `commands.*`, `cases.*`, `main.cc`) and the audit's `c++ edges` lints those with the target flags. | rebuild 6.2 |
| 2026-11-12 | Our libudev, Build | The libudev stamp also follows `build.mk`, so an edit of its name, ABI major, version or Links relinks it (the link flags are not in a flags file). | rebuild 6.2: `component_rebuilds.bats`, run for real, found a `build.mk` edit remade nothing |
| 2026-11-12 | gui-check | `LibinputSession::InitialDevices()` is the one collection of the devices libinput adds at start, shared by `devices` and the cases; `Next` gives a core `KeyEvent` for keys. | rebuild 6.3: spike-1 architecture-reviewer 11 |
| 2026-11-12 | gui-check | `ChildProcess::Start` forks with one child-to-parent pipe and the child closes the inherited descriptors; a timed-out `Wait` kills and reaps the child, as does the destructor; the hotplug watcher restarts its deadline after each event it reports. | rebuild 6.4: spike-1 resource-leak-reviewer 1, spike-2 resource-leak-reviewer 1, spike-1 bug-reviewer 6 |
| 2026-11-12 | gui-check | `RunAllCases` owns the libinput session, opened before the table and passed to the three libinput cases by reference; `Keymap` is a class with `Compile` and `LookUp`; `Face` gains `RenderHasInk`; `InitialDevices()` skips events that are not device adds. | rebuild 6.5: spike-1 architecture-reviewer 10 |
| 2026-11-12 | gui-check | `sys/readiness.h` holds `WaitReadable(fd, Deadline)`, the one bounded wait that `ChildProcess`, `LibinputSession` and the hotplug watcher share; `InitialDevices()` goes on past events that are not device adds, as the design says. | rebuild 6.5: the audit's jscpd (a duplicate poll loop) and lizard (the watcher's complexity) |
| 2026-11-12 | Gates and tests | The body states the test objects' dependency rule (the `.d` headers, the pruning before any compile); the unused `cxx_headers` macro is gone. | rebuild review 2: architecture-reviewer |
| 2026-12-13 | Approach, C++ runtime: `src/libraries/org.llvm.libcxx/`, components `libcxx` and `libcxx-native`, Vendored libraries: `src/<kind>/<bundle>/build.mk` and the `meson_library` template, Our libudev: `src/libraries/org.solibre.udev/`, gui-check: `src/commands/org.solibre.gui-check/`, Fonts: `src/<kind>/<font bundle>/build.mk` and `manifest.kdl`, Build: the Makefile, Gates and tests: `scripts/check`, `scripts/audit`, `scripts/check-lines.sh`, configs, `tests/`, Testing, Boundary rules, Change log | Paths moved by source-layout. | source-layout R14. |
| 2026-12-28 | Gates and tests | The C++ coverage build is `--coverage -O1` (`CXX_COVERAGE`), and the C++ report's branch floor is 79% (`CXX_BRANCH_FLOOR`); the C report keeps 80%. | The slowest render tests ran five to six times faster at `-O1` (`test_demo_boxes` 86 s to 15 s; the audit's coverage pass took 33 min), and the same tests covered 80.5% of its branches against 81.5% at `-O0`, as the compiler adds branches: the user chose the lower floor. |
| 2026-12-28 | Gates and tests | The sanitized C++ build is `-O1 -fno-omit-frame-pointer -fno-optimize-sibling-calls` too (`CXX_SANITIZE`), and so are the native libraries built under the sanitizers. | `test_demo_boxes` ran 117 s at `-O0` and 15 s at `-O1`, for a cold build of it 10% longer (204 s to 224 s); the slowest test programs set the gate's test run. Frame pointers keep every frame in a sanitizer's report. |
