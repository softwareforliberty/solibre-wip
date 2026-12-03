# Solibre

Solibre is an operating system built on the Linux kernel, with a userland designed for
everyday people.

## Building and running

**Prerequisites (host):** Docker, QEMU (`brew install qemu`) and Bash 4.4 or
later (`brew install bash`; macOS ships 3.2).

```sh
make run
```

That command builds the build image, fetches vendor sources, compiles the
kernel, the initramfs, the edition image and the disk image inside Docker, and
boots `build/solibre.img` under UEFI (OVMF, systemd-boot) in a native QEMU
window. Kernel messages also stream to the terminal over serial.
The window shows the display's themed scene (a card with a text field and a
Dark/Light button) under the desktop: a menu bar along the top, whose first
menu, `Solibre`, has About, and whose next shows the focused app's menus, and
a dock along the bottom with a tile for Files and for Toolkit Demo. Click a
tile to start the app, or to bring it back; a blue tile runs, a green one is
the focused app. Files browses your folders. Toolkit Demo has a title bar with
a close button, a heading, a paragraph, two fields, a button that counts
clicks, a button that freezes it for 10 seconds (its window is then marked not
responding but still works), a progress bar and a list of 1,000 rows. An app
keeps running when its last window closes, and quits from its app menu or with
Super+Q. On a Mac, Command is Super, and it reaches Solibre only once the
pointer is in QEMU's window or has clicked in it; before that, Cmd+Q asks to
quit QEMU. You can resize windows. The cursor follows the host pointer, which
QEMU hides while the window is focused, and you get a Bash prompt on the serial
terminal as
the administrator (uid 0), with the toybox commands. On the serial terminal
Ctrl-C interrupts the running command, and Ctrl-A then X quits QEMU (closing the
window does too); `poweroff`, `reboot` and `halt` work in it. If the display
keeps failing, init gives up on it and the window falls back to a text shell on
tty1.
The guest display defaults to 2560x1600, sized for a 2x Retina screen, and the
image ships `display scale=2` for it
(`/library/settings/machine/org.solibre.display/display.kdl`). On other screens,
pick another size with `make run QEMU_RES=1920x1200`; a different `QEMU_RES`
needs a matching `scale` in that file.

| Command | Description |
|---|---|
| `make run` | Build in Docker, boot `build/solibre.img` under UEFI in a QEMU window |
| `make run-direct` | Build, boot the kernel and initramfs directly, for kernel work |
| `make build` | Build only; `build/bzImage`, `build/initramfs.cpio` and `build/solibre.img` land in `build/` |
| `make smoke-test` | Build, boot fresh scratch copies of the image headless (UEFI with a typed Bash session and the display's steps, UEFI again at 2560x1600 for the frame times and the demo's, the desktop's and Files' rows, then direct), and check the logs; `UPDATE_REFERENCES=1 make smoke-test` rewrites its reference images from the screen |
| `make update-references` | Rewrite the display's offline reference images and the smoke test's boxes (the scene's, the demo's, the desktop's and Files') from the renderer as it is now |
| `make update-fuzz-seeds` | Rewrite the fuzzers' seed corpora for the generated decoders from the codecs' test, one real message per id |
| `make docs` | Build the API pages of each bundle that has a `docs/Doxyfile` into `build/docs/<bundle-id>/html/`; it fails on a public declaration with no doc comment |
| `make vendor` | Fetch the vendor sources the store lacks, one folder per pin (nothing is fetched when another checkout already has them) |
| `make shell` | Interactive shell in the build container, vendor sources mounted read-only |
| `make docker-build` | Rebuild the Docker image |
| `make stop` | End this checkout's QEMU (the one booted from its `build/solibre.img`), and no other checkout's |
| `make prune-checkouts` | Remove the Docker containers, images and volumes of worktrees that no longer exist, the run and tree volumes of processes that ended and the vendor folders no checkout pins, and report what it doesn't know, the throwaway worktrees left and the store's size; `DRY_RUN=1` only lists |
| `make trim-store` | Trim the store to its cap now, oldest use first, and print its size; `SOLIBRE_STORE_CAP_GB` sets the cap |
| `make clean` | Remove `build/`, the intermediate build volume and the gate's container, and in a linked worktree its Docker image too |
| `make distclean` | What `clean` removes, and never the store, which every checkout shares |

Builds are incremental. A `make build` with nothing changed runs only the
kernel's own up-to-date check and compares a few small generated files; an
edit recompiles the objects that depend on it, and the initramfs, the UKI and
the disk image are rebuilt only if their content changes. The commit gate, the
audit and `scripts/test-one` keep the test programs' objects in the store, each
compiled once for every checkout, as the kernel and the libraries are, so they
recompile only what no checkout has compiled; a checkout's own build volume
holds small key files and links to the store's entries.

## The commit gate

`scripts/check` runs before every commit. It takes only what the change
could affect, so a typical commit's run takes minutes:

- **clang-tidy** skips a C++ source that was clean before with the same
  inputs: the source after preprocessing, comments included, so every header
  it includes counts; its flags; clang-tidy's version and its configuration.
  While none of the files a clean source came from has changed size or time,
  it isn't even preprocessed. The record of clean sources is in the store's
  `tidy-cache/` folder, which every checkout shares, as a record holds in
  any checkout, so a new worktree's first run doesn't lint everything
  again. Each checkout lists the records its last full lint used, and
  `scripts/check-cleanup`, run as a worktree is removed, or
  `make prune-checkouts`, for a worktree already gone, drops its list and
  every record no other list holds, so the volume doesn't grow as worktrees
  come and go.
- **cppcheck** keeps what it found in each file in `build/cppcheck/`, so it
  analyses again only the files that changed, and its whole-program checks
  still see every file. GCC's analyzer compiles the C files several at once.
- **The slow bats files,** which test the build system and the smoke test,
  run only when a file they read changed: the gate's `SLOW_BATS` table lists
  those paths. Every other bats file runs every time. The slow ones start
  first, and the no-op build's tests run as two shards at once, each in a
  container of its own with its working tree in memory.
- **A unit test program** runs only when it was rebuilt, or the test data
  changed, since it last passed. Each one writes its coverage to a file of
  its own when it runs, and the coverage report merges them, so the floors
  still count the programs that didn't run, and only the ones that did are
  read again.
- **The test objects** are entries of the store, keyed by their source, the
  headers it includes, the flags and the compiler, so a new worktree compiles
  nothing that another checkout compiled. A linked worktree's gate tests are
  built in `build/obj/tests/gate`, named the same in each, so even the
  coverage objects, which name their folder, are the same entries. The gate
  ends by trimming the store to its cap.
- **The secrets scan** reads the changed files, and **ShellCheck** checks the
  changed shell files with every shell file a `source` line joins to them.
- **The quick checks** (the formatters and linters) run in one container per
  checkout, `myfoss-os-gate$S`, kept running between runs and replaced when
  the build image changes.

While you work, `scripts/test-one <test>...` runs only the tests you name,
in seconds: a bats file, or one of its tests as
`tests/scripts/check_mode.bats::<test name>`, a Python test file or folder,
a test program such as `udev-core/test_input_id`, or a C or C++ file. A source stands for every
test program that compiles it, and a header for every one whose objects
include it in the gate's last build. Its programs build in a folder of
their own, so a run never meets the gate's.

`scripts/check-file <path>...` formats and lints the files you name in under
a second, in the gate's container: the formatters rewrite each file, and
the linters report what they find, with the gate's tools and configs. The
vibes hook runs it on each file an agent writes. What needs the whole
project, such as compiling, clang-tidy, cppcheck, mypy, the boundary rules
and the tests, is left to `scripts/check`.

`scripts/tidy-one <file.cc>...` runs clang-tidy on the C++ sources you name
as the gate's `c++ lint` does: with each source's program's flags, skipping
one that was clean before with the same inputs. Run it on the sources you
changed before committing, so a finding shows in about 25 seconds rather
than at the end of a gate run. It took 8 s on `button.cc` when the cache
had it, and 23 s when it didn't (2026-12-02), too slow for `check-file`.

The vibes gate runs `scripts/check` in a throwaway copy of what's staged
(its `# Gate: copy` line), so you can keep working while a commit's checks
run; only staging something refuses the commit. The copy builds with the
checkout's image, volumes and gate test folder, which are warm, and its
files take the checkout's times wherever they match it, so make rebuilds
only what the commit changed. Its containers are its own.

`scripts/check-cleanup` removes what `scripts/check` started for a
throwaway copy of the checkout: every container, volume and image named
with the copy's own suffix. vibes runs it in rules-bite's copies and the
gate's, just before removing each, so their `myfoss-os-gate$S` containers
no longer pile up. In a main checkout it removes nothing.

`scripts/check --all` runs every check on every file, as the audit does, and
`scripts/check --static` runs every check and the static bats files, but no
unit test and no other bats file. The static bats files, `STATIC_BATS` in
`scripts/check`, are the quick ones that most often failed a commit:
`fuzz.bats`, `check_lines.bats`, `docs.bats`, `readme.bats` and
`manifests.bats`. A changed file is one that differs from `HEAD`: staged,
unstaged, or new and not ignored.

While Solibre is in early development, no vulnerability (CVE) check runs
in the commit gate or the audit: their verdict changes whenever a CVE is
published, with no change to the code. Run `scripts/scan-dev-image` when
you import a package into the project, or to check the whole project. It
needs the network.

It scans the development image, the tools the build runs in, for known
vulnerabilities that have a fixed version: its file system with Trivy
(`trivy.yaml`, `.trivyignore`) and its Python tools with pip-audit. None of
these tools ships in `solibre.img`; fix what it finds by bumping the
image's pins.

To bump the pins, run `scripts/apt-pin-versions`. It prints each apt
package the Dockerfile pins with its pinned version and the version the
base image's archive offers now, in a few seconds, with the network.
Change each pin whose two versions differ, rebuild, and commit through the
gate. A `-` means this architecture's archive has no such package, as for
the other architecture's cross compilers.

`scripts/scan-dev-image` also scans what ships. `python -m tools.sbom`
writes a parts list of the image, `build/sbom.cdx.json` in CycloneDX,
from each `vendor/*/*/get.sh`'s pin and the CPE name its `CPE` line gives
(a package NVD has no CPE for says so on a `# No CPE:` line instead).
Grype matches it against NVD and fails on every finding, as NVD gives no
fixed version to tell them apart. Fix a finding by bumping the package's
`get.sh` to a release that fixes it, or, when it can't affect the image,
add a rule to `.grype.yaml`'s `ignore` with the reason and a date to look
again. The kernel isn't matched by CVE, as NVD lists thousands against
any version, mostly for code the config leaves out: the scan fails
instead when the pinned release isn't the latest of its series on
kernel.org.

The target is x86_64. The build container runs at the host's native
architecture and uses the `x86_64-linux-gnu` toolchain, so builds aren't
emulated on Apple Silicon.

## Several checkouts at once

Every linked git worktree has its own Docker names and its own QEMU window, so
sessions in parallel worktrees never clash. A worktree's suffix `$S` is
`-<folder>-<hash>`, from its folder name and a six-character hash of its path
(`sh scripts/checkout-suffix.sh` prints it); the main checkout's is empty, so
its names are the ones it always had:

| Resource | Name |
|---|---|
| Build image | `myfoss-os-dev$S` |
| Audit's amd64 image | `myfoss-os-dev-amd64$S` |
| Build objects volume | `myfoss-os-build-obj$S` |
| The gate's container | `myfoss-os-gate$S` |
| A run volume, which holds one run's writes and goes with the run | `myfoss-os-run-<tool>-p<pid>$S` |
| A tree volume, a gate copy's view of its checkout's build objects volume, with the copy's writes in its run volume | `myfoss-os-tree-<tool>-p<pid>$S` |
| The store, one for every checkout: its entries, the vendor sources in `vendor/<pkg>@<VERSION>-<hash>/`, one folder per package and pin, and clang-tidy's cache in `tidy-cache/` | `myfoss-os-store` |

Every other container is short-lived, and its name says why it exists:
`myfoss-os-<tool>-<purpose>-<detail>-p<pid>$S`, where the pid is the
process that started it, so two runs at once never clash.

| Started by | Name |
|---|---|
| A `make` target | `myfoss-os-make-<target>-p<pid>$S` |
| The gate, for one of its checks | `myfoss-os-check-<check>-p<pid>$S`, such as `myfoss-os-check-config-compile-fail-cases-p…` |
| The gate, for a bats file | `myfoss-os-check-shell-tests-<file>-<shard>of<shards>-p<pid>$S` |
| `scripts/test-one` | `myfoss-os-test-one-p<pid>$S` |
| `scripts/tidy-one` | `myfoss-os-tidy-one-p<pid>$S` |
| The audit, for one of its checks | `myfoss-os-audit-<check>-p<pid>$S`, such as `myfoss-os-audit-shell-coverage-smoke_test-2of3-p…` |
| The audit's mutation testing, for one program | `myfoss-os-audit-c-mutation-tests-<program>-p<pid>$S` |
| `make vendor`'s fill | `myfoss-os-fill-vendor-<list or fill>-p<pid>$S` |
| The smoke test's screen comparisons | `myfoss-os-smoke-display-p<pid>$S` |

Docker's layer cache, and the Docker daemon's CPU and memory, are still shared by
every checkout.

- **Vendor sources.** Each package has one folder per pin in the store,
  shared by every checkout whose `get.sh` is the same, so a new worktree
  downloads nothing another checkout has already fetched. `make vendor` fills
  only the folders the store lacks, in a stage it renames into place, and
  every container mounts them read-only.
- **`make run` and `make run-direct`** title the window `QEMU Solibre -
  <folder>`, and **`make stop`** ends only the QEMU that this checkout booted.
- **`make clean` and `make distclean`** remove only this checkout's names.
  When a worktree is deleted its volumes, image and gate container stay behind;
  `make prune-checkouts` removes them, and `make prune-checkouts DRY_RUN=1`
  lists them first. It counts the suffixed names of another clone's worktrees on
  the same Docker as orphaned, so don't run it when you keep several clones.
- **Measuring in a worktree.** A worktree made to time something, such as a
  spike's baseline, keeps its own image and volumes, so the checkout's
  builds never skew its timings. Warm it before the first timing: run
  `make vendor`, which fills only what no checkout has, then each command to be
  timed once, untimed. Compiles come from the store's entries, and
  clang-tidy's results from the store's `tidy-cache/`, though a
  source not clean in any checkout yet is linted. Run `make distclean` in
  it before
  `git worktree remove`, or `make prune-checkouts` after.
- **Jobs.** `make build JOBS=4` (also `JOBS=4 scripts/check`) sets the job
  count; give each checkout a lower one, such as `JOBS=2`, when several build at
  once.
- **Disk.** The store holds what every checkout builds, once: its entries,
  and the vendor sources, about 4.3 GB for all of them. A worktree's own build
  volume holds only small key files, links and what `make build` assembles, so
  it needs far less than it did. Every script that starts a build first checks
  the free space of the host disk and of Docker's, and refuses, with `disk
  floor: <n> GB free on <place>, under the floor of <m> GB`, below a floor of
  60 GB; `SOLIBRE_DISK_FLOOR_GB` sets it in whole GB and `0` turns it off.
  `make clean`, `make prune-checkouts`, `make trim-store` and
  `scripts/migrate-store` never check it, so space can always be freed.
- **The store's cap.** The store's entries are capped at 50 GB, set in whole GB
  by `SOLIBRE_STORE_CAP_GB`. The gate's tests, `scripts/test-one`'s programs,
  the audit's mutation tests and `make trim-store` trim an over-full store to
  90% of its cap, oldest use first, never an entry used in the last hour. The
  vendor folders and `tidy-cache/` are neither counted nor trimmed; `make
  prune-checkouts` removes a vendor folder once no checkout pins it.
- **Leftovers of the old layout.** `scripts/migrate-store` lists the volumes
  that the layout before the store left on this Docker, with their sizes, and
  removes nothing; `scripts/migrate-store --remove` removes this checkout's
  vendor volumes and the volumes by pin, and `--remove --other-checkouts` also
  other checkouts' vendor volumes, the old compiler cache's volume and the
  old clang-tidy cache's, whose files it copies into the store's `tidy-cache/`
  first.
- **Memory.** Several kernel builds, or several QEMU guests of 2 GB each, at
  once can exhaust the memory of Docker Desktop's VM.

## Layout

- `src/<bundle-id>/` holds our own system components, one self-contained
  folder per bundle, e.g. `src/org.solibre.init/`.
- `docs/README.md` indexes the docs. Each bundle's usage docs are in its own
  `docs/` folder, such as `src/org.solibre.config/docs/`, and `make docs` builds
  the API pages from its public header.
- `config/paths.kdl` declares every path of the Solibre filesystem hierarchy
  once. The build generates the C header and the make fragment from it.
- `docs/specs/filesystem-hierarchy/` holds the hierarchy standard (the spec)
  and the design of the first boot; `docs/specs/console-shell/` holds the
  console shell's.
- `config/identities.kdl` declares the system users the GUI runs under (the
  display core, the scene workers and apps): one uid and gid each. The build
  compiles it into a C header, and the edition init can start a program as
  one of them.
- `src/org.solibre.sandbox/` is the seccomp sandbox helper that a process
  links to drop to a fixed allow-list of system calls. Its `sandbox-check`
  command checks the sandbox in the booted system.
- `src/org.solibre.udev/` is our `libudev`-compatible library (C++23 behind a C
  interface) that libinput runs on, and `src/org.solibre.gui-check/` is the
  `gui-check` command, which lists input devices and shapes text in the booted
  system. `src/org.llvm.libcxx/` holds the build settings of the C++ runtime,
  and `src/org.freetype/`, `src/io.github.harfbuzz/`,
  `src/org.freedesktop.libevdev/`, `src/org.bitmath.mtdev/`,
  `src/org.freedesktop.libinput/`, `src/org.xkbcommon/`,
  `src/io.github.adah1972.libunibreak/` and `src/io.github.tehreer.sheenbidi/`
  those of the vendored libraries. The font bundles are `src/me.rsms.inter/`,
  `src/io.github.notofonts.noto-sans/`, `src/com.google.noto-color-emoji/` and
  `src/com.jetbrains.mono/`.
- `src/org.solibre.display/` is the display bundle: two helpers, each
  root and with a socket of its own, the device helper (`device-helper`, which
  opens the screen and input devices for the core and makes the runtime
  folder) and the process helper (`process-helper`, which starts, signals and
  sweeps the workers, the test clients and the demo),
  the display core (`display-core`, running as `display`, which draws the
  scene and reads input), the scene worker (`display-worker`, running as
  `display-worker`, one for each app, which holds the app's scene and draws its
  windows), the test client (`test-client`, an app), the theme and the settings,
  and the protocol schemas in `src/org.solibre.display/protocol/`;
  `src/org.solibre.kdl/` is our KDL parser (C++23), which the core reads its
  theme and settings with. `tools/protogen/` generates the C++ encoders and
  decoders from the schemas.
- `src/org.solibre.config/` is the config server (`config-server`, running as
  `config`, which owns every app's and component's settings and watches
  their files), the C++23 client library apps link (`config.h`, namespace
  `solibre::config`) and `config-probe`, the test client; its usage docs for app
  authors are in `src/org.solibre.config/docs/`. `src/org.solibre.service-kit/`
  holds the edges the services share.
- `src/org.solibre.toolkit/` is the app toolkit (C++23, namespace
  `solibre::toolkit`) that builds windows and widgets on the app interface, and
  `src/org.solibre.demo/` is the demo app built on it, which the dock starts;
  their usage docs are in `src/org.solibre.toolkit/docs/`,
  `src/org.solibre.demo/docs/` and `src/org.solibre.display/docs/` (the
  toolkit-demo spec in `docs/specs/toolkit-demo/`).
- `src/org.solibre.desktop/` is the desktop, the menu bar and the dock, which
  the display's startup file starts, and `src/org.solibre.files/` is Files, the
  browser of your folders; both are built on the toolkit, and their usage docs
  are in `src/org.solibre.desktop/docs/` and `src/org.solibre.files/docs/` (the
  desktop spec in `docs/specs/desktop/`, and `docs/adr/` for its decisions).
  Their icons, and the demo's, are SVG files in `icons/`, which the build
  rasterises on the host with `rsvg-convert` and `tools/icongen/` into the PAM
  files the toolkit reads.
- `config/kernel.config` is our kernel config fragment, merged over the
  upstream x86_64 defconfig.
- `vendor/<category>/<reverse-domain-name>/` holds third-party dependencies,
  e.g. `vendor/kernel/org.kernel.linux/`. Each package has a committed `get.sh`
  that fetches a pinned, checksummed release into the package's `src/`
  directory, which is never committed. The shell comes from three of them:
  `vendor/libraries/org.libc.musl/` (the C library), `vendor/commands/org.gnu.bash/`
  (Bash 5.3) and `vendor/commands/net.landley.toybox/` (the commands). Their
  settings, profile and terminal description are `src/org.libc.musl/`,
  `src/org.gnu.bash/` and `src/net.landley.toybox/`. The GUI toolchain's
  libraries are `vendor/libraries/org.llvm.libcxx/` (the C++ runtime),
  `vendor/libraries/org.freetype/`, `vendor/libraries/io.github.harfbuzz/`,
  `vendor/libraries/org.freedesktop.libevdev/`,
  `vendor/libraries/org.bitmath.mtdev/`,
  `vendor/libraries/org.freedesktop.libinput/`,
  `vendor/libraries/org.xkbcommon/`,
  `vendor/libraries/io.github.adah1972.libunibreak/` (line, grapheme and word
  breaks) and `vendor/libraries/io.github.tehreer.sheenbidi/` (bidirectional
  text), with the keymap data in
  `vendor/libraries/org.freedesktop.xkeyboard-config/`. Its fonts are
  `vendor/fonts/me.rsms.inter/`, `vendor/fonts/com.google.noto-color-emoji/`,
  `vendor/fonts/com.jetbrains.mono/` and Noto Sans, whose Latin, Greek and
  Cyrillic files are in `vendor/fonts/io.github.notofonts.noto-sans/` and its
  Arabic, Hebrew, Devanagari and Thai files in
  `vendor/fonts/io.github.notofonts.noto-sans-arabic/`,
  `vendor/fonts/io.github.notofonts.noto-sans-hebrew/`,
  `vendor/fonts/io.github.notofonts.noto-sans-devanagari/` and
  `vendor/fonts/io.github.notofonts.noto-sans-thai/`. The KDL parser's
  conformance data is `vendor/test-data/dev.kdl.spec/`, kdl-org's test cases,
  which is only ever read by the tests.

Vendor `src/` directories and intermediate build trees live in Docker volumes,
not on the host filesystem. The kernel tree contains filenames that differ only
in case, which macOS's default case-insensitive filesystem would silently
merge. Volumes also build much faster than the host bind mount. On the host,
those `src/` directories show up empty; use `make shell` to browse them.
