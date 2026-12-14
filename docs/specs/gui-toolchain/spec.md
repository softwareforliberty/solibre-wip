# Spec: gui-toolchain

## Summary

Solibre gains what the GUI is built from, following `docs/architecture/gui.md`
("Input and output", "Text and fonts", "Language and code"): a C++23
toolchain on our dynamically linked musl, built with `-fno-exceptions`;
FreeType, HarfBuzz, libevdev, mtdev, libinput and xkbcommon, vendored
pristine and built from source with that toolchain; our own
`libudev`-compatible library, so libinput runs unmodified on
`/virtual/kernel` and `/virtual/devices`, hotplug included, for a non-root
process; and the Inter, Noto Sans, Noto Color Emoji and JetBrains Mono font
bundles. A `gui-check` command in the booted OS lists the input devices
libinput sees, shapes text with HarfBuzz through FreeType, and runs a fixed
set of cases that a new smoke step checks. The users are the `display-core`,
`scene-workers` and `toolkit-demo` tasks, and the developer through
`make run` and `make smoke-test`.

## Scope

**In scope:**

- The C++ toolchain and runtime (R1 to R6), and gui.md's "For the specs to
  settle" bullet (R44).
- The `get.sh` of each package in [Vendored sources](#vendored-sources),
  `scripts/fetch-release.sh` taking zip archives and single files, and the
  signing keys.
- `src/<kind>/<bundle-id>/` for each new bundle: build settings and manifests;
  `src/libraries/org.solibre.udev/` (our libudev) and `src/commands/org.solibre.gui-check/`.
- The Makefile and Dockerfile rules, `config/kernel.config`, the smoke test,
  `scripts/check`, `scripts/audit`, the tests under `tests/`, the README,
  and console-shell's Edition layout and Smoke test (R45).

**Out of scope:**

- The seat helper, passing device descriptors, DRM/KMS and the display
  core: the `display-core` task.
- udev's rules, hwdb and database: every property they add, such as
  `LIBINPUT_DEVICE_GROUP`, `MOUSE_DPI`, `ID_INPUT_TRACKBALL`,
  `ID_INTEGRATION` and keyboard remaps, is absent; and `input_id`'s
  `ID_INPUT_WIDTH_MM` and `ID_INPUT_HEIGHT_MM`, which need the device
  opened (R21).
- libwacom, libinput's tools, Lua plugins and debug GUI; xkbcommon's X11,
  Wayland and registry parts; Compose sequences (dead keys), which need
  libX11's locale data.
- FreeType's zlib, bzip2, PNG, Brotli and HarfBuzz options, so compressed
  and WOFF fonts don't load; HarfBuzz's GLib, ICU, Graphite, Cairo and
  fontconfig parts; line breaking and bidi libraries (`toolkit-demo`).
- Building the sandbox helper for musl, and libFuzzer harnesses
  (`scene-workers`).
- Font discovery and fallback: callers name font files.

## Definitions

- **Console-shell, process-identities:** `docs/specs/console-shell/spec.md`
  and `docs/specs/process-identities/spec.md`; "console-shell R2" is its R2.
- **Pinned release, release record, no-change build, loader, temp folder:**
  as console-shell defines them.
- **The toolchain:** the C and C++ compilers, flags and C++ runtime this
  task adds, targeting x86-64 Linux with the musl bundle's `libc.so`.
  **The toolchain's output** is musl's build output (headers, `libc.so`,
  crt files), the vendored kernel's UAPI headers, and the C++ runtime's
  (headers and `libc++.so.1`).
- **Device:** a folder under `/virtual/kernel/devices` that holds a
  `uevent` file, as systemd's libudev defines it.
- **Our C++:** every C++ source under `src/` and `tests/`.
- **Library bundle folder:** `/system/current/libraries/<bundle>/<abi-major>`.
- **Our libudev:** `libudev.so.1`, built from `src/libraries/org.solibre.udev/`.
- **Sysfs root:** `/virtual/kernel`. **Device root:** `/virtual/devices`.
- **Input device:** a device whose subsystem is `input`; an **event
  device** is one whose sysname is `event` followed by digits.
- **Capabilities of a device:** the files `capabilities/ev`, `key`, `rel`,
  `abs`, `sw` and `properties` of the device or of its nearest ancestor of
  subsystem `input` that has them.
- **Non-root identity:** `display`'s uid and gid from
  `config/identities.kdl`, with no supplementary groups and no capability,
  as process-identities R4 gives a program.
- **The test keyboard:** a uinput device `gui-check` makes, named
  `gui-check keyboard`, with `EV_KEY` and the key codes 1 to 31.
- **Timeout:** 5 seconds, the longest any single wait in `gui-check` lasts.

## Requirements

### Toolchain

- **R1:** The build compiles our C++ with the flags in
  [Toolchain](#toolchain), and links it against the C++ runtime bundle and
  the musl bundle. Each program it links has the loader as its program
  interpreter, and every ELF file it links meets R40.
- **R2:** `throw`, `try`, `catch`, `typeid` and a `dynamic_cast` that needs
  RTTI (a downcast or cross-cast) in our C++ fail to compile.
- **R3:** No ELF file built from our sources imports or defines
  `__cxa_throw`, `__cxa_allocate_exception`, `__cxa_begin_catch`,
  `__gxx_personality_v0` or `_Unwind_Resume`. A test program built with a
  sanitizer (Q1) is exempt, as the sanitizer runtime linked into it
  defines `__cxa_throw`.
- **R4:** In a program built with the toolchain, a call the standard
  library reports by throwing, such as `std::vector<int>{}.at(0)`, ends the
  process with `SIGABRT`. A failed libc++ hardening check, such as
  `operator[]` out of range on a `std::vector`, ends it with `SIGILL`: the
  runtime is built with the fast hardening mode as its default, so no
  source file sets the mode.
- **R5:** The C++ runtime is LLVM's libc++ with libc++abi, 18.1, built
  out of tree from its pinned source with the build image's Clang 18, with
  exceptions and RTTI off in the runtime itself, and installed as one
  shared library, `libc++.so.1`, in its own library bundle
  ([Library bundles](#library-bundles)). No program or library links the
  runtime statically.
- **R6:** Each vendored C library is compiled with the toolchain's C
  compiler, and HarfBuzz with its C++ compiler and HarfBuzz's own default
  flags, which disable exceptions and RTTI.

### Vendored sources

- **R7:** Each package in [Vendored sources](#vendored-sources) has a
  `get.sh` that pins one release, the latest stable one when the spike pins
  it, except libc++'s, the newest 18.1 release, to match the build image's
  Clang 18. Each fetches through `scripts/fetch-release.sh`, with upstream's
  signature where upstream signs, and console-shell R2 to R7 hold for it.
- **R8:** `scripts/fetch-release.sh` also takes a `.zip` archive, and a
  single file that isn't an archive, which it stores as is under its file
  name. An archive, tar or zip, whose entries all sit under one top folder
  is extracted without that folder; any other is extracted whole. R2 to R4
  of console-shell hold for all three.
- **R9:** No file under any `vendor/*/*/src` is written by a build step,
  and no build step downloads anything: `make build`'s compile step
  succeeds in a container with no network.
- **R10:** Each hard-coded Unix path of the vendored libraries and the C++
  runtime is handled as its row in [Unix paths](#unix-paths) says, by the
  first treatment that works, as console-shell R22 orders them. The table
  is complete from the spike's `strings` and source sweep; a path the
  rebuild finds is added in that order. No shim is added, and
  nothing creates a legacy folder. No ELF file this task adds has a build
  path, such as one under `build/obj`, in its `RPATH` or `RUNPATH`
  (`readelf -d`), the only place the loader reads one; the unused build-path
  text Meson's install leaves in the `.dynstr` of `libharfbuzz.so.0` and
  `libinput.so.10` is allowed, as are the relative source paths, such as
  `../../../../vendor/libraries/…`, that `__FILE__` puts in the assertion
  messages of `libevdev.so.2`, `libinput.so.10` and `libxkbcommon.so.0`.

### Building

- **R11:** Each vendored library is configured and built out of tree
  under `build/obj`, with the options in its `src/<kind>/<bundle-id>/build.mk`,
  including those in [Library options](#library-options), and its outputs
  are installed into its bundle only when their bytes change.
- **R12:** libinput's quirks folder and override file, and xkbcommon's
  keymap data folders, are the paths in [Library options](#library-options),
  set only through those libraries' build options. Acceptance: `strings`
  over `libinput.so.10` and `libxkbcommon.so.0` shows each set path and none
  of the defaults those rows replace.
- **R13:** A no-change build runs no step of the toolchain, the native C++
  runtime (R46), any vendored library, xkeyboard-config, our libudev,
  `gui-check` or `mkfs.erofs`. The audit's
  `no-change build` check and `make_noop_build.bats` cover the steps
  `make build` runs; `component_rebuilds.bats` covers the native C++
  runtime, which `make build` never builds (R46), and makes its native
  goals itself before its first test.
  Now: mutation-scope R36.
- **R14:** A component recompiles when one of its build inputs changes,
  and not when only another component's inputs change, as console-shell R14
  defines it. The inputs are: the C++ runtime's pinned version, its
  `build.mk`, musl's build output and the vendored kernel's UAPI headers;
  the native C++ runtime's (R46), the
  same pinned version and `build.mk`; each vendored library's pinned
  version, its `build.mk`, the toolchain's output, and the outputs of the
  libraries it links ([Library bundles](#library-bundles)); our libudev's
  and `gui-check`'s sources, the toolchain's output and the libraries they
  link; and xkeyboard-config's pinned version and its options in
  [Library options](#library-options), which rebuild only its keymap data,
  not `libxkbcommon.so.0`. Font files, licences and
  `manifest.kdl` files are copied, not compiled: editing or re-pinning one
  rebuilds only the edition image. `component_rebuilds.bats` and the
  no-change checks of R13 cover every component here, the keymap data
  included, as for console-shell R14.
  Now: mutation-scope R36.
- **R15:** A rebuild that produces byte-identical bundle files doesn't
  rebuild the edition image or `build/solibre.img`.
- **R16:** The build image gains only the tools these builds and checks
  need, each pinned as the Dockerfile pins its tools, with a
  `tests/build/tools.bats` case each. console-shell Q4 holds.
  Now: mutation-scope R36.

### Our libudev

- **R17:** `src/libraries/org.solibre.udev/`, written in C++23 behind a C interface
  (its header's declarations in `extern "C"` when compiled as C++, and
  usable from C), builds `libudev.so.1` (soname
  `libudev.so.1`), its header `libudev.h`, and a `libudev.pc` used only to
  build libinput. It exports exactly the functions in
  [libudev functions](#libudev-functions), with libudev's C signatures, each
  behaving as systemd's libudev man pages say for devices under the sysfs
  root, except as R18 to R27 say. It prints nothing, except the message
  libc++ writes to stderr as R4 ends the process with `SIGABRT`, such as on
  allocation failure.
- **R18:** A device's syspath is the sysfs root followed by its kernel
  devpath, such as `/virtual/kernel/devices/platform/i8042/serio0/input/input1/event1`.
  `udev_device_new_from_syspath` takes a path under the sysfs root, or the
  same path under `/sys/`, which it reads under the sysfs root and never
  opens. It resolves the path, `..` and symlinks such as those under
  `class/` included, and the device's syspath is the resolved path. A path
  that resolves outside the sysfs root, and any other path, returns `NULL`
  with `errno` `EINVAL`, and a path with no device there returns `NULL` with
  `errno` `ENODEV`.
- **R19:** A device's devnode is the device root, `/`, then its `DEVNAME`,
  such as `/virtual/devices/input/event1`; a device without `DEVNAME` has
  none (`NULL`).
- **R20:** A device's properties are exactly: the `KEY=value` lines of its
  `uevent` file, or for a monitor's device its message's; `DEVNAME` as R19
  gives it; `DEVPATH`; `SUBSYSTEM`; and for an input device, R21's.
  `udev_device_get_is_initialized` returns 1 for every device.
- **R21:** For every input device, the `ID_INPUT` and `ID_INPUT_*`
  properties and their values are exactly those systemd 258's `input_id`
  builtin sets for the same capabilities, except `ID_INPUT_WIDTH_MM` and
  `ID_INPUT_HEIGHT_MM`, which need the device opened (R26) and are never
  set. Acceptance: test fixtures from
  QEMU's PS/2 keyboard, PS/2 mouse and USB tablet, a touchpad, a
  touchscreen, a joystick, an accelerometer, a tablet pen and its pad, a
  pointing stick and a lid switch, each with its expected properties.
- **R22:** `udev_enumerate_scan_devices` lists each device that matches
  the subsystem and sysname matches added (sysnames as `fnmatch(3)`
  patterns), once, in syspath order. A device matches when it matches any
  match of each kind added; with none of a kind added, every device matches
  that kind. A device that disappears during the scan is left out.
- **R23:** `udev_monitor_new_from_netlink` with `"udev"` or `"kernel"`
  returns a monitor of the kernel's uevents; any other name returns `NULL`
  with `errno` `EINVAL`. Once receiving is enabled, its fd is readable while
  an event is pending, and `udev_monitor_receive_device` returns the next
  event that passes its filters, with its action and R20's properties. An
  event passes when it matches any subsystem and devtype filter added (a
  `NULL` devtype matching any), or when none is added. R21's properties
  are worked out when the event is received; a `remove` event's device, and
  one whose capabilities can't be read by then, carries only R20's
  properties, without R21's. With no event pending, it returns `NULL` with
  `errno` `EAGAIN` without blocking.
- **R24:** A uevent message is dropped, with no effect, when its sender
  isn't the kernel (netlink port id other than 0), it was truncated, or it
  lacks `ACTION`, `DEVPATH` or `SUBSYSTEM`; `udev_monitor_receive_device`
  goes on to the next message.
- **R25:** Every function behaves the same in a process running as the
  non-root identity as in one running as uid 0, except that
  `udev_device_get_sysattr_value` on a file the non-root identity can't
  read, such as DMI's `product_serial`, returns `NULL` with `errno`
  `EACCES` for it.
- **R26:** Our libudev opens nothing under the device root and no path
  outside the sysfs root, apart from its netlink socket. The event devices
  libinput uses are opened only by libinput's caller, in `open_restricted`.
- **R27:** Each `_ref` and `_unref` function counts references as libudev
  does; the last `_unref` frees the object and everything only it held.

### libinput on our libudev

- **R28:** libinput, unmodified, built against our libudev, with its udev
  backend on seat `seat0`: adds each event device whose `ID_INPUT` is 1,
  which `open_restricted` opens and which libinput itself accepts (not,
  for example, q35's `PC Speaker`, a joystick or an accelerometer), at start
  and whenever the kernel adds one; and removes it when the kernel removes
  it. `gui-check`'s cases show it for a keyboard and a pointer only (R31).

### gui-check

- **R29:** `gui-check devices` creates a libinput context on our libudev,
  assigns seat `seat0`, prints one [device line](#gui-check-output) for
  each device libinput adds at start, in the numeric order of their event
  numbers, and exits 0. Its `open_restricted` opens the devnode it's given
  with libinput's flags plus `O_CLOEXEC` and returns the negative errno on
  failure; `close_restricted` closes it. libinput's messages of error
  priority go to stderr as `gui-check: libinput: <message>`. When the
  context can't be created or the seat can't be assigned, it prints
  `gui-check: cannot start libinput` to stderr and exits 1.
- **R30:** `gui-check shape <font file> <text>` loads face 0 of the font
  with FreeType at 16 pixels per em, unhinted, shapes the text with
  HarfBuzz through that face, with the direction, script and language
  HarfBuzz guesses, prints one [glyph line](#gui-check-output) per glyph in
  HarfBuzz's output order, and exits 0. Invalid UTF-8 shapes as HarfBuzz's
  replacement character, and empty text prints nothing. A font FreeType
  can't load prints `gui-check: <font file>: <FreeType's error string>` to
  stderr and exits 1.
- **R31:** `gui-check` with no arguments, run as uid 0, runs each case in
  [Cases](#cases) in order, prints one line per case, and exits 0 when every
  case passed and 1 otherwise. Run as another uid, it prints
  `gui-check: needs uid 0` to stderr and exits 1. A case that runs as the
  non-root identity does so in a child process. The test keyboard is
  destroyed before `gui-check` exits, whatever the cases' outcome. It writes
  no file.
- **R32:** Any other arguments print
  `usage: gui-check [devices | shape <font file> <text>]` to stderr and exit
  2.

### Fonts and the edition image

- **R33:** Each font bundle holds exactly the files in its
  [Font bundles](#font-bundles) row, each a byte-for-byte copy of the file
  from its pinned release, and `manifest.kdl`.
- **R34:** Each new library bundle's licence files are byte-for-byte
  copies of those its row in [Library bundles](#library-bundles) names.
- **R35:** Each new bundle has `src/<kind>/<bundle-id>/manifest.kdl`, a valid KDL
  v2 document whose only content is a comment saying the manifest format is
  designed later, copied unchanged into the bundle.
  Now: source-layout R26: a library's manifest also holds its library node.
- **R36:** The edition image gains exactly the entries in
  [Edition layout](#edition-layout); console-shell R17's other rules hold.
- **R37:** The libinput bundle holds every `.quirks` file of the pinned
  release's `quirks/` folder, byte for byte, in its `libinput` folder; the
  xkbcommon bundle's `xkb` folder holds every file the pinned
  xkeyboard-config, built with its options in
  [Library options](#library-options), installs in the folder its
  `xkb-base` option names, each symlink there copied as the file it
  resolves to, so the bundle holds no symlink.
- **R38:** `config/kernel.config` sets `CONFIG_INPUT_EVDEV=y`,
  `CONFIG_INPUT_UINPUT=y` and its prerequisite `CONFIG_INPUT_MISC=y`, so
  `scripts/check-kconfig.sh` fails the build if any doesn't take.
- **R39:** Nothing new in the edition image or on the main partition is a
  legacy folder, and after the smoke test's session `/` still holds exactly
  the seven folders.
- **R40:** Every ELF file this task adds to the edition is an x86-64 ELF
  file with no `RPATH`, whose `NEEDED` entries are `libc.so` or a file in
  a library bundle folder its `RUNPATH` names. Its `RUNPATH` names only
  those absolute library bundle folders its `NEEDED` entries need. A
  program's interpreter is the loader.

### Running and testing

- **R41:** The smoke test's UEFI session gains the `gui` step in
  [Smoke test](#smoke-test), after `sandbox`, and then the `root listing`
  step again, before `powers off`, so that R39's `/` is listed after the
  session has run gui-check, libinput, xkbcommon and the uinput keyboard.
- **R42:** `tests/build/edition_image.bats` checks R33 to R37 and R40
  against the built image, and R3 on `libudev.so.1` and `gui-check`; a
  `tests/build/` bats file checks R2 to R4 by compiling small programs with
  the toolchain and running them in the amd64 image.
  Now: mutation-scope R36.
- **R43:** The README's layout section names the new `vendor/` and `src/`
  folders and says `gui-check` lists input devices and shapes text in the
  booted system.
- **R44:** gui.md's "For the specs to settle" bullet under "Language and
  code" gives the settled runtime (R5), RTTI (R2), and the build of the
  third-party libraries (R6, R11, R40), and its task row for
  `gui-toolchain` names the runtime the spike proved.
- **R45:** console-shell's [Edition layout](../console-shell/spec.md#edition-layout)
  gains this spec's entries and its [Smoke test](../console-shell/spec.md#smoke-test)
  the `gui` row (R45) and the `root listing after gui` row (R39, R41), with
  one change log row for each, naming the requirement that adds it.
- **R46:** The C++ test programs Q1 and Q3 run natively are compiled with
  the flags in [Toolchain](#toolchain) other than its target, musl and
  `-O2`, and linked against libc++ and libc++abi built for the build
  image's own architecture from the same pinned source and with the same
  settings as R5. This native C++ runtime is built out of tree under
  `build/obj` by the build of the native C++ test programs, which
  `scripts/check` and the audit run, before the first of them. `make build`
  never builds it, and the test programs' build rebuilds it only when one of
  its R14 inputs changed. R2 to R4 hold for these programs,
  with two differences: R3 holds only for those built without sanitizers,
  as R3 says, and a failed hardening check ends the process with the
  architecture's trap signal, which is `SIGTRAP` on arm64 and `SIGILL` on
  x86-64. R42's toolchain bats file also builds its programs natively,
  without sanitizers, and checks R2 to R4 on them as this requirement
  states.
  Now: mutation-scope R36.

## Interfaces

### Toolchain

| Item | Value |
| --- | --- |
| Compiler | the build image's Clang 18, `--target=x86_64-linux-musl`, against the musl bundle's headers and `libc.so` |
| Standard | `-std=c++23` |
| Exceptions, RTTI | `-fno-exceptions -fno-rtti` |
| Warnings | `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wold-style-cast -Wnon-virtual-dtor -Woverloaded-virtual -Wdocumentation -Wunused-member-function -Wunused-template -Werror` |
| Code | `-O2`, `-fPIC` for shared libraries |
| Library checks | libc++'s fast hardening mode, the runtime's default (R4) |
| Errors | `std::expected` values (gui.md) |

### Vendored sources

Versions are pinned by the spike (R7). Each licence file is named in
[Library bundles](#library-bundles) or [Font bundles](#font-bundles).

| Folder | Name | Archive | Verified by |
| --- | --- | --- | --- |
| `vendor/libraries/org.llvm.libcxx` | `llvm` | `llvm-project-<v>.src.tar.xz`, LLVM's GitHub release | `.sig`, then SHA-256 |
| `vendor/libraries/org.freetype` | `freetype` | `download.savannah.gnu.org/releases/freetype/freetype-<v>.tar.xz` | `.sig`, then SHA-256 |
| `vendor/libraries/io.github.harfbuzz` | `harfbuzz` | `harfbuzz-<v>.tar.xz`, HarfBuzz's GitHub release | SHA-256 |
| `vendor/libraries/org.freedesktop.libevdev` | `libevdev` | `freedesktop.org/software/libevdev/libevdev-<v>.tar.xz` | `.sig`, then SHA-256 |
| `vendor/libraries/org.bitmath.mtdev` | `mtdev` | `bitmath.se/org/code/mtdev/mtdev-<v>.tar.bz2` | SHA-256 (no signature exists) |
| `vendor/libraries/org.freedesktop.libinput` | `libinput` | `libinput-<v>.tar.gz`, freedesktop GitLab's generated `/-/archive/<v>/` tarball | SHA-256 |
| `vendor/libraries/org.xkbcommon` | `libxkbcommon` | `xkbcommon-<v>.tar.gz`, GitHub's generated `archive/refs/tags/` tarball | SHA-256 |
| `vendor/libraries/org.freedesktop.xkeyboard-config` | `xkeyboard-config` | `x.org/releases/individual/data/xkeyboard-config/xkeyboard-config-<v>.tar.xz` | `.sig`, then SHA-256 |
| `vendor/fonts/me.rsms.inter` | `inter` | `Inter-<v>.zip`, Inter's GitHub release | SHA-256 |
| `vendor/fonts/io.github.notofonts.noto-sans` and `…noto-sans-<script>` for `arabic`, `hebrew`, `devanagari` and `thai` | `noto-sans`, `noto-sans-<script>` | `<Family>-v<v>.zip`, the notofonts GitHub release | SHA-256 |
| `vendor/fonts/com.google.noto-color-emoji` | `noto-color-emoji` | `2D/fonts/Noto-COLRv1.ttf` and `2D/fonts/LICENSE` of the noto-emoji release's tag, each fetched as a single file (R8) | SHA-256 |
| `vendor/fonts/com.jetbrains.mono` | `jetbrains-mono` | `JetBrainsMono-<v>.zip`, JetBrains' GitHub release | SHA-256 |

### Library bundles

Each folder is a library bundle folder holding its library, its licence
files and `manifest.kdl`. "Links" names the bundles its `NEEDED` entries
come from, besides musl.

| Bundle | ABI | Library | Licence files | Links |
| --- | --- | --- | --- | --- |
| `org.llvm.libcxx` | 1 | `libc++.so.1` | `LICENSE.TXT` (libcxx's) | — |
| `org.freetype` | 6 | `libfreetype.so.6` | `LICENSE.TXT`, `FTL.TXT` | — |
| `io.github.harfbuzz` | 0 | `libharfbuzz.so.0` | `COPYING` | `org.freetype` |
| `org.freedesktop.libevdev` | 2 | `libevdev.so.2` | `COPYING` | — |
| `org.bitmath.mtdev` | 1 | `libmtdev.so.1` | `COPYING` | — |
| `org.solibre.udev` | 1 | `libudev.so.1` | none | `org.llvm.libcxx` |
| `org.freedesktop.libinput` | 10 | `libinput.so.10` | `COPYING` | `org.solibre.udev`, `org.freedesktop.libevdev`, `org.bitmath.mtdev` |
| `org.xkbcommon` | 0 | `libxkbcommon.so.0` | `LICENSE`, and xkeyboard-config's `COPYING` as `xkb/COPYING` | — |

`gui-check` links `org.solibre.udev`, `org.freedesktop.libinput`,
`org.xkbcommon`, `org.freetype`, `io.github.harfbuzz` and `org.llvm.libcxx`.

### Library options

| Library | Option | Value |
| --- | --- | --- |
| libinput | quirks folder | `<libinput bundle>/libinput` |
| libinput | override file | `/library/settings/machine/org.freedesktop.libinput/libinput/local-overrides.quirks` |
| libinput | off | libwacom, Lua plugins, debug GUI, tests, documentation; its tools have no option, so they are built but not shipped |
| libinput | library folder (`--libdir`) | `<libinput bundle>` |
| xkbcommon | config root | `<xkbcommon bundle>/xkb` |
| xkbcommon | extra path | `/library/settings/machine/org.xkbcommon` |
| xkbcommon | versioned and unversioned extension paths | `/library/settings/machine/org.xkbcommon/xkb.d` and `…/xkb-unversioned.d` |
| xkbcommon | X locale root | `<xkbcommon bundle>/locale`, which doesn't exist, so Compose is off |
| xkbcommon | defaults | rules `evdev`, model `pc105`, layout `us` |
| xkbcommon | off | X11, Wayland, registry, tools, documentation |
| xkeyboard-config | off | `nls`, `xorg-rules-symlinks` |
| FreeType | on, off | `error_strings` on (R30); zlib, bzip2, PNG, HarfBuzz, Brotli off |
| HarfBuzz | on, off | FreeType on; GLib, GObject, Cairo, ICU, Graphite, fontconfig, tests, utilities, documentation off |
| libevdev, mtdev | off | tests, documentation, static libraries |

### libudev functions

The functions the pinned libinput (1.32.0) imports from libudev, by `nm -D -u`
on the built `libinput.so.10`, then those gui-check and R20, R22 and R25 need.

Imported by libinput: `udev_new`, `udev_ref`, `udev_unref`;
`udev_device_new_from_syspath`, `udev_device_new_from_devnum`,
`udev_device_ref`, `udev_device_unref`, `udev_device_get_udev`,
`udev_device_get_syspath`, `udev_device_get_sysname`,
`udev_device_get_devnode`, `udev_device_get_action`,
`udev_device_get_parent`, `udev_device_get_property_value`,
`udev_device_get_is_initialized`; `udev_enumerate_new`,
`udev_enumerate_unref`, `udev_enumerate_add_match_subsystem`,
`udev_enumerate_scan_devices`, `udev_enumerate_get_list_entry`;
`udev_list_entry_get_next`, `udev_list_entry_get_name`;
`udev_monitor_new_from_netlink`, `udev_monitor_unref`,
`udev_monitor_filter_add_match_subsystem_devtype`,
`udev_monitor_enable_receiving`, `udev_monitor_get_fd`,
`udev_monitor_receive_device`.

Also exported, which libinput does not import: `udev_device_get_devnum`,
`udev_device_get_parent_with_subsystem_devtype`,
`udev_device_get_sysattr_value` (R25, and gui-check's parent `name`),
`udev_device_get_properties_list_entry`, `udev_list_entry_get_value` (R20's
exact property set) and `udev_enumerate_add_match_sysname` (R22).

### Unix paths

The table is complete, from the spike's `strings` over every built ELF file
and its sweep of the sources. A path the rebuild finds is added in
console-shell R22's order, with a change log row.

| Path | Used by | Treatment | Effect |
| --- | --- | --- | --- |
| `/usr/share/libinput` | libinput quirks | build option ([Library options](#library-options)) | |
| `/etc/libinput/local-overrides.quirks` | libinput | build option | read from machine settings when present |
| `/sys/devices/virtual/dmi/id` | libinput quirk matching, through libudev | Solibre layer: our libudev reads it under the sysfs root (R18) | DMI quirks match |
| `/sys/firmware/devicetree/base/compatible` | libinput quirk matching, opened by libinput itself | disabled: the path doesn't exist | device-tree quirks don't match |
| `/usr/share/X11/xkb`, `/etc/xkb` | xkbcommon keymap data | build option | |
| `<xkeyboard-config root>.d` and `<xkeyboard-config root without -<major>>.d`, such as `/usr/share/xkeyboard-config-2.d` and `/usr/share/xkeyboard-config.d`: the versioned and unversioned extension folders xkbcommon derives from xkeyboard-config's pkg-config file when its build sees one | xkbcommon keymap data | build option: both are set ([Library options](#library-options)), so no default is computed, and `strings` shows no `xkeyboard-config-2.d` or `xkeyboard-config.d` | read from machine settings when present |
| `/usr/share/X11/locale` | xkbcommon Compose | build option, pointing at a folder that doesn't exist: disabled | Compose tables fail to load |
| `$HOME/.xkb`, `$XDG_CONFIG_HOME/xkb`, `$HOME/.config/xkb`, `$HOME/.XCompose` | xkbcommon | Solibre layer: `HOME` and `XDG_CONFIG_HOME` unset | skipped |
| `/dev/urandom` | libc++'s headers, as `std::random_device`'s default token | none: it is compiled only into a program that constructs `std::random_device`, and none of ours does | none |
| `/dev/uinput`, `/dev/input/%s`, `/sys/devices/virtual/input/` strings | libevdev's uinput helpers | no option exists: the strings stay in `libevdev.so.2`, and nothing calls the helpers | none |
| `<xkbcommon bundle>/X11/xkb` | xkbcommon's legacy root fallback, `<datadir>/X11/xkb` | build option: `--datadir` is the xkbcommon bundle folder, so the fallback names a folder that doesn't exist | none |
| `<libinput bundle>/libinput/plugins`, `<machine settings>/libinput/plugins` | libinput plugin folders | build option: `--libdir` is the libinput bundle folder ([Library options](#library-options)), and plugins are off | none load |
| `$XDG_RUNTIME_DIR/libinput/`, else `/run/user/<euid>/libinput/` | libinput quirks | Solibre layer: `XDG_RUNTIME_DIR` is unset, and the fallback folder doesn't exist: disabled | no runtime quirks load |
| `/sys/devices/virtual/input/`, as a syspath prefix | libinput's `udev_device_is_virtual`, on the syspath our libudev gives | none: accepted ([Assumptions](#assumptions)) | our syspaths begin `/virtual/kernel/`, so libinput never tags a uinput device virtual, and its debounce, mouse-wheel and tablet-smoothing plugins treat it as hardware |
| `/sys` | our libudev's alias for the sysfs root, the one absolute literal in it (R18) | Solibre layer: callers' `/sys/` paths are read under the sysfs root | none on a real `/sys` |
| `/tmp` | libc++ `temp_directory_path` | Solibre layer: `TMPDIR` | |

### gui-check output

Device line: `<sysname>: <name>: <capabilities>`, the capabilities being
those libinput reports, among `keyboard`, `pointer`, `touch`,
`tablet-tool`, `tablet-pad`, `gesture` and `switch`, in that order, joined
by `,`, or `none`. Example: `event1: AT Translated Set 2 keyboard: keyboard`.

Glyph line: `<glyph id> <cluster> <x advance> <y advance> <x offset> <y offset>`,
positions in 1/64 pixel.

Escaping: in a device line's `<name>`, in R29's `<message>` after its
final newline is dropped, and in the name of the hotplug case's device that
a failure reason quotes (the child's report of it too, so that a newline in
it cannot end the line), each byte below `0x20` and the byte `0x7f` is
written as `\x` and two lowercase hex digits, such as `\x1b`.

Case line: `gui-check: <case>: ok`, or
`gui-check: <case>: failed (<reason>)`, the reason a short phrase naming
the first unmet condition, such as `timed out waiting for add`.

### Cases

Fonts are the upright files of their bundles, shaped as R30 says.

| Case | What it does | Passes when |
| --- | --- | --- |
| `c++ runtime` | formats 42 with `std::format("{:>5}")`, sorts `{3, 1, 2}`, returns 7 through a `std::expected`, and sets a value from a `std::thread` it then joins | it gets `   42`, `{1, 2, 3}`, 7 and the thread's value |
| `libudev lists devices as display` | a child running as the non-root identity enumerates input devices; the parent does the same as uid 0 | both list the same, non-empty set of event devices, with the same devnodes and `ID_INPUT*` properties |
| `libudev sees hotplug as display` | a child running as the non-root identity monitors `input` events and tells the parent once receiving is enabled; the parent then makes the test keyboard, and destroys it once the child reports `add` | within the timeout of each wait, the child is receiving, gets `add` for an event device whose parent's `name` is `gui-check keyboard` and whose `ID_INPUT_KEYBOARD` is `1`, then `remove` for the same syspath |
| `libinput lists devices` | uses the libinput context of `gui-check devices`, which `gui-check` opens before the cases and shares among the three libinput cases (so it is listening through the cases before them, and an error it logs there counts against `libinput loads quirks`) | a device with `keyboard` and one with `pointer` are added |
| `libinput loads quirks` | the same context | libinput logged no error-priority message |
| `libinput sees hotplug` | with that context, makes the test keyboard, writes `KEY_A` pressed then released, then destroys it | within the timeout of each: a device `gui-check keyboard` with `keyboard` is added, key 30 is pressed and released, and that device is removed |
| `xkbcommon maps keys` | compiles the keymap for rules `evdev`, model `pc105`, layout `us` from its default paths, and looks up keycode 38 | it compiles, and gives keysym `a`, and `A` with Shift down |
| `freetype renders` | renders `A` with Inter at 16 pixels per em, `FT_RENDER_MODE_NORMAL` | the bitmap has a non-zero pixel |
| `harfbuzz kerns` | shapes `AV`, then `A`, with Inter | `AV` gives 2 glyphs, the first advancing less than `A` alone |
| `harfbuzz joins arabic` | shapes `بيت`, then `ب`, with Noto Sans Arabic | 6 glyphs (a base and a dots mark per letter) with clusters 4, 4, 2, 2, 0, 0, and the base at cluster 0 differs from the base of `ب` alone |
| `harfbuzz forms emoji` | shapes U+1F44D U+1F3FD with Noto Color Emoji | one glyph, cluster 0, glyph id not 0 |
| `monospace advances` | shapes `iW` with JetBrains Mono | 2 glyphs with the same non-zero advance |

### Font bundles

Each is `/system/current/fonts/<bundle>/`. The spike confirms each file's
name in its release.

| Bundle | Font files | Licence file |
| --- | --- | --- |
| `me.rsms.inter` | `InterVariable.ttf`, `InterVariable-Italic.ttf` | `LICENSE.txt` |
| `io.github.notofonts.noto-sans` | the variable fonts in each release archive's `unhinted/variable-ttf` folder (Thai's is `unhinted/variable`): Noto Sans (upright and italic) and Noto Sans Arabic, Hebrew, Devanagari and Thai | each release's `OFL.txt`, as `<Family>-OFL.txt` |
| `com.google.noto-color-emoji` | `Noto-COLRv1.ttf`, the COLRv1 font | `2D/fonts/LICENSE`, as `OFL.txt` |
| `com.jetbrains.mono` | `JetBrainsMono[wght].ttf`, `JetBrainsMono-Italic[wght].ttf` | `OFL.txt` |

### Edition layout

Folders are `dir 0755`; libraries and `gui-check` are `file 0755`; every
other file is `file 0644`; all owned by uid and gid 0. No entry is a
symlink.

```text
commands/org.solibre.gui-check/{gui-check,manifest.kdl}
fonts/
fonts/<bundle>/                      each row of Font bundles, with its files and manifest.kdl
libraries/<bundle>/<abi>/            each row of Library bundles, with its files and manifest.kdl
libraries/org.freedesktop.libinput/10/libinput/<name>.quirks   (R37)
libraries/org.xkbcommon/0/xkb/…                                (R37)
```

### Smoke test

As console-shell's [Smoke test](../console-shell/spec.md#smoke-test), with
one more row, whose step waits up to 60 seconds, followed by the
`root listing` row again, labelled `root listing after gui` (R39):

| Label | Sends | Passes when |
| --- | --- | --- |
| `gui` | `(cd "$(mktemp -d)" \|\| exit; g=/system/current/commands/org.solibre.gui-check/gui-check; i=/system/current/fonts/me.rsms.inter/InterVariable.ttf; "$g" devices; "$g"; echo "status $?"; echo "A [$("$g" shape "$i" A)]"; echo "empty [$("$g" shape "$i" '')]"; echo "bad [$("$g" shape "$i" $'\xff')]"; "$g" shape missing.ttf A; echo "status $?"; "$g" bogus; echo "status $?"; shopt -s dotglob nullglob; f=(*); echo "files ${#f[@]}")⏎` | in this order: a line matching `event[0-9]+: AT Translated Set 2 keyboard: keyboard`, then a line ending in `: pointer` (a pointer line before the keyboard's alone does not pass), the twelve `ok` lines of [Cases](#cases) in order, `status 0`, a line matching `A \[[1-9][0-9]* 0 [1-9][0-9]* 0 0 0\]`, `empty []`, a line matching `bad \[[0-9]+ 0 [1-9][0-9]* 0 0 0\]` (one glyph, R30's replacement character), `gui-check: missing.ttf: cannot open resource`, `status 1`, R32's usage line, `status 2`, then `files 0` |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: Mull's 80% for every C++ test program, the 80% gcovr
  branch floor over our C++ outside tests, and every C++ test program run
  under AddressSanitizer and UndefinedBehaviorSanitizer. The floor leaves
  out `gui-check`'s code that calls FreeType, HarfBuzz, xkbcommon,
  libinput, our libudev or uinput, or runs a child as the non-root
  identity, and its case table and `main`; the `gui` smoke step proves
  them, R30's and R32's outcomes included. R29's failure path
  (`gui-check: cannot start libinput`, exit 1) and the routing of libinput's
  error messages to standard error have no run that reaches them in the
  smoke test or natively, except the format of the message line; that is
  accepted. `gui-check`'s pure core stays
  under the floor, tested natively: argument parsing with R32's usage
  error, R31's uid check, and the device, glyph and case lines.
- **Q2:** Both scripts name `languages/C++` on their `Guides:` lines and
  run the C++ guide's tools over our C++ with its configs: clang-format,
  clang-tidy, the warning flags above, the Clang Static Analyzer, Cppcheck,
  Flawfinder, Opengrep's C++ rules, lizard, jscpd and Mull. The C sources
  keep their own clang-format style.
- **Q3:** Our libudev's tests cover R17 to R27 natively: its pure parts
  (R21's classification, uevent parsing, matching) against fixtures, and
  its edges against fake sysfs trees in temporary folders and socket
  pairs. They also run as a non-root uid in the audit's read-only
  container, with no capability added. The kernel's own uevents are proven
  only by `gui-check` in the booted system.
- **Q4:** `make smoke-test` still meets console-shell Q1, under 5 minutes
  after an up-to-date `make build`.
  Now: desktop Q5 (console-shell Q1's limit is 7 minutes).
- **Q5:** Every new or changed file passes its guide's linters; kinds with
  no guide, such as `.quirks` files and the signing keys, go on the
  scripts' `# No guide` lines.

## Constraints

- **Vendor rule, zero legacy folders and incremental builds** as
  console-shell says: no dependency source or file its build generates is
  edited or patched, and a dependency is adapted only through its build
  options, then the Solibre layer, then a shim.
- **C++:** C++23 with `-fno-exceptions`; errors are `std::expected`
  values, which replaces the C++ guide's advice to throw. Every hierarchy
  path comes from `paths.h`, identities from `identities.h`, and bundle
  ids from the Makefile, as the init's do.
- **Earlier tasks:** identities come from `config/identities.kdl`; the
  sandbox helper stays `src/commands/org.solibre.sandbox`; Python tools import as
  `tools.<pkg>` and run as `python -m tools.<pkg>`. The init and its
  checks are unchanged.
- **Host:** as console-shell: QEMU 11.1 from Homebrew and Bash 4.4 or
  later.

## Assumptions

- libinput's build makes only a shared library, so every vendored library
  is a shared library bundle, found through absolute `RUNPATH` entries
  (R40). Not chosen: musl's path file, which lives in an `etc` folder;
  `LD_LIBRARY_PATH`, which every caller would have to set; static linking,
  which libinput's build doesn't offer.
- Bundle ids are the reverse domain of each upstream's home; the vendor
  categories are `libraries` and the new `fonts`.
- Library bundles ship only the library and its licences: headers, `.pc`
  files and static libraries stay in `build/obj`. Each library is shipped
  under its soname, with no version symlinks.
- FreeType is used under its FTL licence, so its bundle carries
  `LICENSE.TXT` and `FTL.TXT`.
- Variable font files where upstream ships them; hinting is left to
  FreeType.
- Syspaths are reported under `/virtual/kernel`, and `/sys/` paths are
  accepted as aliases (R18). Not chosen: reporting `/sys` paths, which hands
  every caller a legacy path; rejecting them, which loses libinput's DMI
  quirks.
- `ID_INPUT*` follows systemd 258's `input_id` builtin, whose rules have
  been stable for years. With no hwdb, libinput uses its own defaults and
  quirks, and each device is its own device group.
- Hotplug is proven with uinput (R38), which needs uid 0. Not chosen:
  QMP `device_add` in the smoke test, which `display-core` brings.
- The non-root proof is our libudev in a child running as `display`;
  libinput runs as uid 0 and opens devices itself, as the task says. Not
  chosen: a descriptor-passing opener in `gui-check`, the seat helper's job.
- The keymap defaults are xkbcommon's own (`evdev`, `pc105`, `us`); the
  layout setting comes with `display-core`.
- `gui-check` is a command bundle of its own, called by its full path, so
  the shell's `PATH` is unchanged.
- Infer isn't run: it publishes no arm64 Linux build, and the gate runs
  natively on arm64. OSV-Scanner reads no vendored source; the pins are in
  each `get.sh`.
- Release assets are preferred over GitHub-generated archives, whose bytes
  can change. libinput and xkbcommon publish no release asset, so their pins
  are GitLab's and GitHub's generated tag archives; their SHA-256 pins make
  a regenerated archive fail `make vendor` rather than change the source.
- Spike risks, settled before the design is final: libc++ on musl with
  Clang 18 (crt files, `libgcc`, no unwinder); our libudev satisfying
  libinput unmodified, hotplug included, and the real list of
  [libudev functions](#libudev-functions); the paths in the built
  libraries; the fonts' file names and archive layouts; the glyph counts
  and clusters the `harfbuzz` cases expect; and QEMU's device names.
- User decision, C++ runtime (R5): LLVM's libc++ and libc++abi 18.1,
  built with the build image's Clang 18, so one compiler and one library
  version serve the target build, the sanitizer tests and Mull (R46); moving past
  18 means moving Clang and Mull's plugin together. Not chosen: libstdc++
  from a vendored GCC built as an x86_64-linux-musl cross compiler.
- User decision, RTTI (R2, [Toolchain](#toolchain)): off, `-fno-rtti`, so
  there's no `dynamic_cast`, `typeid` or UBSan `vptr` check. Not chosen:
  RTTI on.
- User decision, runtime linkage (R5): one shared `libc++.so.1` in the
  library bundle `org.llvm.libcxx`, as musl is shared. Not chosen: linking
  the runtime statically into each program and library.
- User decision, keymap data (R37): xkeyboard-config is vendored and its
  data installed in the xkbcommon bundle's `xkb` folder. Not chosen: the
  same data in a bundle of its own; our own minimal US keymap files in
  `src/`.
- User decision, emoji (R33, [Font bundles](#font-bundles)): Noto Color
  Emoji's COLRv1 font, with no new dependency; painting its layers is the
  renderer's job in a later task. Not chosen: the CBDT bitmap font, which
  would need libpng and zlib vendored.
- User decision, Noto Sans (R33, [Font bundles](#font-bundles)): Noto Sans
  (Latin, Greek, Cyrillic) plus Noto Sans Arabic, Hebrew, Devanagari and
  Thai, each script a vendor package; more scripts come later as packages.
  Not chosen: Noto Sans alone; adding Noto Sans CJK.
- User decision, our libudev's language (R17): C++23 behind a C
  interface. Not chosen: C99, as the init and the sandbox helper are.
- User decision, Q1's coverage floor: the `gui-check` code Q1 names is
  left out of gcovr and proven by the smoke step.
  Not chosen: native builds of FreeType, HarfBuzz and xkbcommon to test it
  natively, three more builds that still leave libinput and uinput
  untestable in a container.
- User decision, build paths (R10): the check is that no ELF file's
  `RUNPATH` or `RPATH` (`readelf -d`), the only place the loader reads,
  names a build path; the unused build-path text Meson's install leaves in
  `.dynstr` (`libharfbuzz.so.0`, `libinput.so.10`) is allowed. Not chosen: a
  post-install step that rewrites the binaries to strip the text; building
  the Meson libraries outside `build/obj`.
- User decision, virtual input devices (R10, [Unix paths](#unix-paths)):
  libinput never tags a device virtual, as our syspaths don't begin
  `/sys/devices/virtual/input/`, so its debounce, mouse-wheel and
  tablet-smoothing plugins treat uinput devices as hardware; accepted, and
  `display-core` can revisit it if a virtual device needs it. Not chosen:
  reporting syspaths under `/sys/`, which hands every caller a legacy path;
  a shim, which R10 forbids.
- User decision, source paths in assertion messages (R10): the relative
  `__FILE__` paths in the vendored libraries are allowed as inert text, as
  the `.dynstr` text is, since nothing opens them. Not chosen:
  `-fmacro-prefix-map` in the target C config to rewrite them.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-06 | R13 | `component_rebuilds.bats` makes the native goals itself before its first test. | audit `build outputs`: on a checkout newer than the native stamps, tests 16, 19 and 23 saw the stale native goals as pending. |
| 2026-11-11 | R13, R46 | R46 says the native C++ test programs' build, which `scripts/check` and the audit run, builds the native C++ runtime, and `make build` never does; R13 says `component_rebuilds.bats` covers its no-change build. | spec-reviewer 1 (spec-3): neither said which target builds it, nor which check covers it. |
| 2026-11-11 | Q1, Assumptions | Q1's gcovr floor leaves out `gui-check`'s code that calls the target-only libraries, which the `gui` smoke step proves; its pure core stays under the floor. Recorded as a user decision. | design: those edges can't run in the gate; the user chose this over native builds of the libraries. |
| 2026-11-11 | Definitions, R14 | The toolchain's output includes the vendored kernel's UAPI headers. | design: libc++, mtdev, libinput, our libudev and `gui-check` compile against them, so a kernel re-pin must rebuild them. |
| 2026-11-11 | R14 | The C++ runtime's inputs include the vendored kernel's UAPI headers. | spec-reviewer 2 (spec-4): R14 gave libc++ only musl's output, so a kernel re-pin left it stale. |
| 2026-11-11 | Q1, Assumptions | Q1 names the `gui-check` code left out of the floor (the calls to FreeType, HarfBuzz, xkbcommon, libinput, our libudev and uinput, the non-root child, the case table and `main`), and puts argument parsing, R31's uid check and the output lines in the natively tested core. | spec-reviewer 1 and 3 (spec-4): "the target-only libraries" was undefined, and R31's uid error and R32 had no test. |
| 2026-11-11 | Smoke test | The `gui` row also runs `gui-check shape` on Inter with `A`, empty text and invalid UTF-8, on a missing font, and with bad arguments, checking each output and status. | spec-reviewer 1 (spec-4): nothing ran R30's paths or R32, which Q1 leaves to the smoke step. |
| 2026-11-11 | R38 | Names `CONFIG_INPUT_MISC`, `CONFIG_INPUT_UINPUT`'s prerequisite. | spec-reviewer 15 (spike-1) |
| 2026-11-11 | Vendored sources | The spike pinned: LLVM 18.1.8 (key expired in May 2026, which gpgv still accepts), FreeType 2.15.0, HarfBuzz 15.1.0, libevdev 1.14.0, mtdev 1.1.7 (from bitmath.se; no signature exists), libinput 1.32.0 (GitLab archive), libxkbcommon 1.13.2 (GitHub tag archive: it ships no release asset), xkeyboard-config 2.48, Inter 4.1, Noto Sans 2.015, Arabic 2.013, Hebrew 3.001, Devanagari 2.007, Thai 2.002, JetBrains Mono 2.304, Noto Color Emoji v2026-09-24-unicode18_0. | spike: R7 |
| 2026-11-11 | Vendored sources, Font bundles, Assumptions | mtdev's host is `bitmath.se`, unsigned; libinput and xkbcommon are generated tag archives, recorded in Assumptions; the emoji licence is `2D/fonts/LICENSE`. The change log's libinput import count is 28. | spec-reviewer 13 and 14 (spike-1) |
| 2026-11-11 | Vendored sources, Font bundles | Noto Color Emoji's files are under `2D/fonts/` in the newest tag. Noto Sans Thai keeps its variable font in `unhinted/variable`. | spike: the pinned releases' layouts |
| 2026-11-11 | Library bundles | HarfBuzz links FreeType only; it needs no `libc++.so.1`. | spike: `readelf -d` on the built library |
| 2026-11-11 | Library options, Unix paths | Added xkbcommon's versioned and unversioned extension paths, in machine settings, and the defaults they replace. | spec-reviewer 8 (spike-1) |
| 2026-11-11 | Unix paths | xkbcommon's extension-folder row names its defaults, `<xkeyboard-config root>.d` and the root without its `-<major>` suffix plus `.d`, from xkeyboard-config's pkg-config file (xkbcommon 1.13.2 `meson.build`:83-150), and the names R12's `strings` check looks for: `xkeyboard-config-2.d` and `xkeyboard-config.d`. | spec-reviewer 1 (spec-6); the coordinator's check of the source |
| 2026-11-11 | libudev functions | The list is libinput's `nm` output (28 functions) plus six that R20, R22, R25 and gui-check use. | spike: R17 |
| 2026-11-11 | R17 | Our libudev prints nothing except libc++'s message as R4 ends the process. | spec-reviewer 11 (spike-1): libc++'s verbose abort writes to stderr. |
| 2026-11-11 | Library options, Unix paths | libinput's `--libdir` is its bundle folder, so its plugin folder is the row's path, not a build folder. | spec-reviewer 6 (spike-1) |
| 2026-11-11 | Library options | libinput has no option for its tools: they are built but not shipped. | spec-reviewer 9 (spike-1) |
| 2026-11-12 | gui-check output | Device names and libinput's messages escape control bytes as `\xNN`. | security-reviewer 1 (spike-1): a device's name can hold terminal escapes. |
| 2026-11-12 | Cases | `harfbuzz joins arabic` expects 6 glyphs with clusters 4, 4, 2, 2, 0, 0. | spike: Noto Sans Arabic 2.013 shapes each letter as a base and a dots mark |
| 2026-11-12 | Unix paths | Rows added for libevdev's uinput strings, xkbcommon's legacy root and libinput's plugin folders. | spike: `strings` over the built libraries (R10) |
| 2026-11-12 | R40, R10 | Meson's install replaces the build `RPATH` but leaves its text in `.dynstr`, so `strings` on `libharfbuzz.so.0` and `libinput.so.10` shows a `build/obj` path. | spike |
| 2026-11-12 | R10, Assumptions | R10's build-path check is that no new ELF file's `RUNPATH` or `RPATH` names a build path; the `.dynstr` text in `libharfbuzz.so.0` and `libinput.so.10` is allowed. Recorded as a user decision. | spec-reviewer 1, architecture-reviewer 1 (spike-1); the user's answer |
| 2026-11-12 | Unix paths | Deleted the `/dev/uinput` row that said "disabled", contradicting libevdev's row, which gains `/dev/input/%s`. | spec-reviewer 2 (spike-1) |
| 2026-11-12 | Unix paths, Open questions | Added libinput's runtime quirks folder (disabled) and its `/sys/devices/virtual/input/` syspath test (an open question); `/dev/urandom` is in libc++'s headers, not `libc++.so.1`; removed `/usr/share/zoneinfo`, which the built `libc++.so.1` doesn't hold. | spec-reviewer 7 (spike-1) |
| 2026-11-12 | Unix paths, Assumptions, Open questions | libinput's `/sys/devices/virtual/input/` syspath test is accepted: uinput devices are treated as hardware. Recorded as a user decision. | spec-reviewer 7 (spike-1); the user's answer |
| 2026-11-12 | R10, Assumptions, Open questions | The relative `__FILE__` source paths in the vendored libraries' assertion messages are allowed. Recorded as a user decision. | spec-reviewer 1 (spike-1); the user's answer |
| 2026-11-12 | R10, Unix paths | The table is complete from the spike's `strings` and source sweep; a path the rebuild finds is added in console-shell R22's order, with a change log row. | spec-reviewer 2 (spec-6) |
| 2026-11-12 | Unix paths | xkbcommon's legacy root fallback is `<xkbcommon bundle>/X11/xkb`, not `<xkbcommon bundle>/../X11/xkb`. | spec-reviewer 3 (spike-2): `strings` on `libxkbcommon.so.0` shows `/system/current/libraries/org.xkbcommon/0/X11/xkb`. |
| 2026-11-12 | gui-check output, Cases | The escaping also covers the parent's name in the `libudev sees hotplug as display` failure reason and in the child's report of it; `libinput sees hotplug` waits for the release of key 30 itself, not of any key. | rebuild review 1: security-reviewer 1, bug-reviewer 4 |
| 2026-11-12 | R39, R41, Smoke test | The smoke test lists `/` again after the `gui` step (`root listing after gui`), and the `gui` step needs the keyboard's line before a pointer line, as its row said. | rebuild review 1: spec-reviewer 3, 6 |
| 2026-11-12 | Cases | The `libinput lists devices` row says the context is opened before the cases and shared by the three libinput cases, as the design does. | rebuild review 1: spec-reviewer 5 |
| 2026-11-12 | Q1 | R29's failure path (`cannot start libinput`, exit 1) and the routing of libinput's error messages are accepted as unproven; only their line format is tested. | rebuild review 1: spec-reviewer 7 |
| 2026-11-12 | Unix paths | Added `/sys`, the alias of the sysfs root R18 accepts, which `strings` shows in `libudev.so.1`. | rebuild 5.9: the `strings` check over the new ELF files |
| 2026-11-12 | R45 | R45 names both console-shell Smoke test rows and the change log row each has. | rebuild review 2: spec-reviewer |
| 2026-11-28 | Q4 | A `Now: desktop Q5` line: console-shell Q1's limit is 7 minutes. | desktop R67 (rebuild-1 entry 1). |
| 2026-12-13 | R13, R14, R16, R42, R46 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | Scope, Definitions, R11, R17, R35, Constraints | Paths moved by source-layout. R35 gains `Now: source-layout R26.` (a library's manifest also holds its library node). | source-layout R14, R39. |
