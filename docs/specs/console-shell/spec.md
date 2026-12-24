# Spec: console-shell

## Summary

After the `init: booted Solibre` banner, Solibre gives the developer an
interactive Bash 5.3 shell on each active console: the QEMU window (a real
VT) and the serial port. Bash and the toybox commands are linked
dynamically against musl, whose loader lives in the edition's musl bundle.
The three sources are fetched pristine by their `get.sh` and never
modified. Every Unix path they assume is handled by an upstream build
option, by the environment and files Solibre gives them, or is disabled
and recorded, so no legacy directory appears. The edition init becomes a
small supervisor: it starts, restarts and reaps the shells and carries out
toybox's `poweroff`, `reboot` and `halt`. The smoke test drives a serial
session. The developer uses the result through `make run` and
`make smoke-test`.

## Scope

**In scope:**

- `vendor/libraries/org.libc.musl/get.sh`,
  `vendor/commands/org.gnu.bash/get.sh`,
  `vendor/commands/net.landley.toybox/get.sh`, one shared fetch helper
  under `scripts/`, the committed signing keys, the kernel's `get.sh` (R6)
  and `.gitignore` for the keys.
- `src/libraries/org.libc.musl/`, `src/commands/org.gnu.bash/`, `src/commands/net.landley.toybox/`:
  manifests, build settings, the Bash profile and terminal description,
  the toybox config.
- The Makefile and Dockerfile rules that build musl, Bash and toybox and
  stage them in the edition image.
- The edition init's new session behaviour (`src/commands/org.solibre.init/`), its
  fakes and tests.
- `scripts/qemu.sh`, `scripts/smoke-test.sh`, `scripts/audit`,
  `scripts/check`, the tests under `tests/`, the README, and the old
  spec's R14, R32, Q1 and Smoke test section (R38).

**Out of scope:**

- Accounts, a login prompt, home folders, persistent shell history.
- A graphical terminal; shells on VTs other than the one `tty0` maps to.
- The component index: `PATH` from manifests, user → machine → edition
  lookup.
- musl overrides for user lookups, DNS, `system()`/`popen()` and the
  temp-file functions; any shim (R23).
- Moving the init itself to musl.
- ncurses and terminfo.
- Bash upstream patches: the bugs `bash53-001` onwards fix stay unfixed,
  a known limit.
- Networking, pseudo-terminals, a process view (`ps` and the like), the
  module loader, time zones and locales.
- Ctrl-Alt-Del as a way to restart the machine: the display's R59 turns it
  off, so init ignores the key's `SIGINT`.
- Scripts whose `#!` line names a legacy path such as `/bin/sh`.

## Definitions

- **Old spec:** `docs/specs/filesystem-hierarchy/spec.md`. "Old R14" is
  its R14.
- **The three sources:** musl, Bash and toybox, vendored as in
  [Vendored sources](#vendored-sources).
- **Pinned release:** the version, archive URL and SHA-256 written in a
  `get.sh`, plus the signing key fingerprint where upstream signs.
- **Release record:** what a `get.sh` leaves in its `src/` beside the
  version stamp `src/.get-version`, so R7 can compare the tree with the
  pinned release without the network.
- **Bundles:** the musl bundle `/system/current/libraries/org.libc.musl/1`,
  the Bash bundle `/system/current/commands/org.gnu.bash` and the toybox
  bundle `/system/current/commands/net.landley.toybox`.
- **Loader:** `<musl bundle>/ld-musl-x86_64.so.1`.
- **Temp folder:** `/virtual/runtime/machine/org.gnu.bash`.
- **Console:** a name R27 keeps from
  `/virtual/kernel/class/tty/console/active`, as it maps it, such as `ttyS0` or `tty1`; its device is
  `/virtual/devices/<name>`.
- **Console shell:** the Bash process init starts on a console (R28).
- **Start failure:** init can't get a console shell to the point of
  executing Bash: the fork, the new session, opening the device, making it
  the controlling terminal, or the `execve` fails.
- **Given up:** a console init no longer starts shells on, for the rest
  of the boot.
- **Shutdown request:** one of the signals in
  [Shutdown](#shutdown) arriving at PID 1.
- **Boot failure:** as the old spec defines it: `init: error: <message>`,
  then power off when the command line has `poweroff`, otherwise idle
  forever.
- **No-change build:** `make build` on a tree where no input changed in
  content since the last build.
- **Prompt:** the text `bash-5.3# `, Bash's default `\s-\v\$ ` for uid 0.

## Requirements

### Vendored sources

- **R1:** The three `get.sh` files in [Vendored sources](#vendored-sources)
  each pin one release. Bash is exactly the `bash-5.3` release archive
  with no patch applied; musl and toybox are each the latest stable
  release when the spike pins it.
- **R2:** When its `src/` has no version stamp, a stamp with another
  version, or no release record it can read, a `get.sh` downloads the archive, checks
  upstream's signature against the committed key with the pinned
  fingerprint where upstream signs, then checks the pinned SHA-256. Only
  then does it empty `src/` (without removing it: it's a volume
  mountpoint), extract the archive, write the release record, and write
  the stamp last. It prints the fetch lines in
  [get.sh output](#getsh-output).
- **R3:** When the stamp holds the pinned version and the release record
  is present and readable, a `get.sh` prints `<name> <version> already present`, uses no
  network and exits 0.
- **R4:** A failed download, a bad signature or a SHA-256 mismatch prints
  its error line in [get.sh output](#getsh-output), exits 1 and leaves
  `src/` as it was; `make vendor` then stops non-zero. An interrupted
  extraction leaves no stamp, so the next run fetches again. An empty
  pinned fingerprint, or a committed key file holding anything but one
  primary key with the pinned fingerprint, is a bad signature: found
  after the download, it prints the `bad signature` line.
- **R5:** The fetch, verify and extract logic is in one helper under
  `scripts/`, which every `get.sh` uses. A `get.sh` holds only its pinned
  release and its name, so upgrading a dependency is a change to its
  `get.sh` alone, plus its key when upstream's signer changes.
- **R6:** The kernel's `get.sh` keeps its version and SHA-256, uses the
  helper (R5), so its errors are the [get.sh output](#getsh-output) lines
  (its other lines already match), and gains the release record. It gains
  no signature check. A kernel
  `src/` fetched before this change has no release record, so it is
  fetched again once.
- **R7:** The audit check `vendor sources pristine`, run after its
  `build` check, compares every `vendor/*/*/src` with its release record
  and passes only when no file, folder or symlink was added, removed or
  changed in content, type or mode, apart from the stamp and the record.
  Otherwise it prints the lines in [Pristine check](#pristine-check) and
  fails. It needs no network. Since 2026-12-16 a tree that passed is not
  hashed again while every entry's path, mode, size, inode, mtime and ctime
  stay as they were (`check --passes`, the work folder's
  `vendor-pristine/`): any write, chmod, rename or new entry changes a
  ctime, which only the kernel sets (W25).
- **R8:** No build step writes under any `vendor/*/*/src`, as old R5
  says: `make build` succeeds with every vendor volume read-only during
  compilation. toybox, which builds in its source folder, is built from a
  copy under `build/obj` to which only our config is added.

### Building

- **R9:** musl is built with the container's `x86_64-linux-gnu-gcc`, out
  of tree under `build/obj`, configured so the dynamic loader it names is
  the loader.
- **R10:** Bash is built out of tree under `build/obj` and linked
  dynamically against that musl, with the build options in
  [Unix paths](#unix-paths) and native language support disabled. In the
  booted shell, `BASH_VERSION` is `5.3.0(1)-release`.
- **R11:** toybox is built from its copy (R8) with the config in
  `src/commands/net.landley.toybox/` and linked dynamically against that musl. The
  enabled applets are exactly those the pinned release's `defconfig`
  enables, minus [Disabled applets](#disabled-applets); no `pending` or
  example applet is enabled. The config enables each of them explicitly;
  every other applet is off, so toybox's `sh` isn't built.
- **R12:** `bash` and `toybox` are x86-64 ELF executables whose program
  interpreter is the loader, whose only `NEEDED` entry is `libc.so`, and
  which have no `RPATH` or `RUNPATH`. `libc.so` is an x86-64 ELF shared
  object.
- **R13:** Old R38 covers the new steps: a no-change build runs no step
  of musl, Bash or toybox (configure, compile, link, the toybox copy) and
  no `mkfs.erofs`. Acceptance: `tests/scripts/make_noop_build.bats`, with
  stand-ins for their outputs, and the audit check `no-change build`,
  which runs `make build` a second time after its `build` check and fails
  if any of those steps, or any old R38 step, ran.
  Now: mutation-scope R36.
- **R14:** A component recompiles when one of its build inputs changes,
  and not when only other components' inputs change. Touching an input
  counts as changing it here, as old R38 allows. The build inputs are:
  - musl: its pinned version or `src/libraries/org.libc.musl/build.mk`;
  - Bash: its pinned version, `src/commands/org.gnu.bash/build.mk`, or musl's
    build output;
  - toybox: its pinned version, `src/commands/net.landley.toybox/config`, the
    kernel's pinned version (for the kernel headers it builds against), or
    musl's build output.

  The bundles' copied files, each `src/<kind>/<bundle-id>/manifest.kdl` and
  Bash's `profile` and `termcap`, are no component's build input: editing
  one copies it into its bundle and rebuilds the edition image, and
  recompiles nothing.

  Acceptance: a `tests/build/` bats test touches each copied file and
  each build input under `src/`, names each pinned version's stamp
  (musl's, Bash's, toybox's and the kernel's) as changed with `make -W`,
  since the vendor volumes are read-only, and checks with `make -n` that
  a build input recompiles only its component and what follows from it,
  and a copied file recompiles nothing.
- **R15:** A rebuild that produces byte-identical bundle files doesn't
  rebuild the edition image or `build/solibre.img`.
- **R16:** The build image gains only the tools these builds and checks
  need, each pinned as the Dockerfile pins its tools, with a
  `tests/build/tools.bats` case for each.
  Now: mutation-scope R36.

### Edition image

- **R17:** The edition image holds exactly the entries in
  [Edition layout](#edition-layout), with those types and modes, owned by
  uid and gid 0. This replaces old R14's list; old R14's other properties
  hold, and the init stays a static executable.
- **R18:** Each bundle's licence file is a byte-for-byte copy of the one
  in its source: musl's `COPYRIGHT`, Bash's `COPYING`, toybox's `LICENSE`.
- **R19:** Each new bundle has `src/<kind>/<bundle-id>/manifest.kdl`, a valid
  KDL v2 document whose only content is a comment saying the manifest
  format is designed later, copied unchanged into the bundle.
  Now: source-layout R26: a library's manifest also holds its library node.
- **R20:** The toybox bundle holds one symlink, with the relative target
  `toybox`, for each name `toybox` prints when run with no arguments,
  other than `toybox` itself, and nothing else besides `toybox`,
  `LICENSE` and `manifest.kdl`. No applet in
  [Disabled applets](#disabled-applets) is among them.
- **R21:** The Bash bundle's `profile` is a Bash file whose only effect is
  `unset MAILCHECK`, so the shell never looks for mail. Its `termcap` is
  the terminal description in [Terminal description](#terminal-description).

### Unix paths

- **R22:** Each hard-coded Unix path of the three sources is handled as
  its row in [Unix paths](#unix-paths) says, by the first treatment that
  works: an upstream build option, the Solibre layer (the environment,
  arguments and files init and the bundles give), a shim, or disabled and
  recorded. A string that never reaches the filesystem, such as Bash's
  `/dev/tcp`, needs no treatment and is written `none`. A path the spike
  finds that the table lacks is added to it,
  with its treatment, before the rebuild. Nothing creates a legacy
  directory: after the smoke test's session, `/` holds exactly the seven
  folders, and neither the edition image nor the main partition holds a
  legacy directory.
- **R23:** This milestone has no shim. A shim is added only when a path
  breaks something this spec requires and neither a build option nor the
  Solibre layer can handle it; each one is then listed in
  [Unix paths](#unix-paths) with its reason, and the design shows why the
  first two treatments fail.
- **R24:** An applet is disabled when the job it exists for needs a
  legacy path, an account, or a role Solibre gives another program; each
  is listed in [Disabled applets](#disabled-applets) with its reason. An
  applet with only some options broken stays, and the broken options are
  recorded in its row of [Unix paths](#unix-paths).

### Console shells

- **R25:** After the banner, unless the command line has `poweroff`, the
  edition init creates the temp folder with mode 0700 (a failure is old
  R26's boot failure `cannot create <path>: <strerror>`), sets up the
  handling of shutdown requests (a failure is the boot failure
  `cannot set up shutdown: <strerror>`), lowers the kernel's console log
  level (R42), then starts the config server, the display's seat helper
  and core (the display-core spec's R32) and a console shell on each
  console but `tty1`, in the order R27 gives. The shell for `tty1` starts
  only after a display failure (the display-core spec's R35).
  Now: seat-helper-split R22.
  Now: pinned-folders R23: the pinned-places service starts after the config
  service's, while it runs.
- **R26:** With `poweroff` on the command line, the edition init behaves
  as old R32 says: it prints `init: powering off`, syncs and powers off,
  starting no shell and creating no temp folder.
- **R27:** The consoles are the names in the active consoles file when
  the edition init starts, in file order: the first 8 names, with later
  ones ignored without a message. A name of 32 bytes or more is ignored
  without a message too, and still counts among the 8. `tty0` is mapped to
  `tty1`; every other name is used as it is. A console named twice after
  mapping gets one shell, which for `tty1` waits for the display (the
  display-core spec's R32 and R35).
- **R28:** A console shell runs `<Bash bundle>/bash` with the arguments
  and environment in [Console shell](#console-shell), as the leader of a
  new session whose controlling terminal is the console, taken from any
  session that still holds it. Its fds 0, 1 and 2 are the console, opened
  read-write, and it inherits no other fd from init. It runs as uid and
  gid 0 with no supplementary groups, in `/`, with umask 0022, every
  signal at its default action and none blocked. While the display runs,
  no shell holds `tty1` (the display-core spec's R35).
- **R29:** On a start failure, init prints
  `init: cannot start a shell on <console>: <strerror>` and gives up that
  console. The other consoles are unaffected.
- **R30:** Whenever no console shell is running and every console has
  been given up, including when the active consoles file couldn't be
  read or named no console, that's the boot failure
  `no shell could be started on any console`. Until a display failure,
  `tty1` counts as not given up (the display-core spec's R36).
- **R31:** When a console shell ends, by exiting or by a signal, init
  starts a new one on that console, no sooner than 1 second after the
  previous one there started. Init prints nothing when a shell starts or
  ends.
- **R32:** Until a boot failure (R34), init reaps every child that ends, including processes
  orphaned to it, so none stays a zombie. Reaping a process that isn't a
  console shell changes nothing else.
- **R33:** On a shutdown request, init carries out [Shutdown](#shutdown)
  in this order: prints the request's message; stops starting shells;
  sends SIGTERM and then SIGHUP to every other process; waits until no
  other process is left or 3 seconds pass, reaping as they end; sends
  SIGKILL to every process left; syncs; calls `reboot(2)` with the
  request's command. If `reboot(2)` returns, init idles forever as after
  a boot failure (R34): it reaps nothing, and a shutdown request has no
  effect.
- **R34:** A shutdown request that arrives while one is being carried
  out is ignored, and a shell that ends during shutdown isn't restarted.
  A request is handled from the moment R25 sets up its handling until a
  boot failure, such as R30's. After that failure init idles forever: it
  reaps no more children, and a shutdown request, such as one sent by
  toybox's `poweroff`, `reboot` or `halt` without `-f`, prints nothing
  and has no effect. Their `-f` forms still work, as
  [Shutdown](#shutdown) says.
- **R35:** A boot failure before the shells start leaves the old
  behaviour: no shell starts, and init doesn't handle shutdown requests.
- **R42:** Before the first shell starts, init sets the kernel's console
  log level to 4 with `syslog(2)`'s `SYSLOG_ACTION_CONSOLE_LEVEL`, so only
  kernel messages of level 3 (error) and more urgent reach the consoles,
  where they would break into a shell's line. The kernel log keeps every
  message, and the boot messages before it still reach the consoles. A
  failure prints `init: cannot lower the console log level: <strerror>`,
  and the shells still start. With `poweroff` on the command line (R26)
  the level is left unchanged.

### Running and testing

- **R36:** `make run` and `make run-direct` keep old R33 and R34
  unchanged. The window shows the display, and the shell on `tty1` only
  after a display failure (the display-core spec's R35); the terminal shows
  the shell on `ttyS0`. QEMU's serial port is `-serial mon:stdio`, so
  Ctrl-C on the terminal reaches the guest and interrupts the command
  running in the serial shell (R28). Ctrl-A then X quits QEMU, as does
  closing the window.
- **R37:** The smoke test's UEFI boot carries out
  [Smoke test](#smoke-test): old R36's output rules hold, the old checks
  and the mount table check still apply, and the session checks follow.
  The direct boot keeps its checks and adds `no shell`. The headless
  serial channel needs no host tool beyond those the scripts already
  need.
- **R38:** The old spec changes, each with a change log row: R14 points
  to this spec's R17; R32's "Otherwise it idles forever" becomes "Otherwise
  it starts the console shells (console-shell R25)"; its Smoke test
  section points to this spec's; its Q1 points to this spec's Q1. The `pid1_finish` and `session_finish`
  comments no longer say init idles forever after the banner.
- **R39:** `tests/build/edition_image.bats` checks R12, R17, R18, R19
  and R20 against the built image.
  Now: mutation-scope R36.
- **R40:** The README says `make run` gives a Bash prompt on the serial
  terminal, while the window shows the display (display-core R51), states
  that on the serial terminal Ctrl-C interrupts the running command, and
  that Ctrl-A then X (or closing the window) quits QEMU. Its layout section
  names the three new `vendor/` and `src/` folders.
- **R41:** Init's messages reach every console for as long as init runs,
  including a console whose shell ended: the end of a session hangs the
  terminal up for every open descriptor, so a write that fails with `EIO`
  is repeated through a descriptor opened for the line.
  Now: seat-helper-split R22.

## Interfaces

### Vendored sources

| Folder | Name | Archive | Verified by | Licence |
| --- | --- | --- | --- | --- |
| `vendor/libraries/org.libc.musl` | `musl` | `https://musl.libc.org/releases/musl-1.2.6.tar.gz` | `.asc` signature, then SHA-256 | MIT, `COPYRIGHT` |
| `vendor/commands/org.gnu.bash` | `bash` | `https://ftp.gnu.org/gnu/bash/bash-5.3.tar.gz` | `.sig` signature, then SHA-256 | GPLv3+, `COPYING` |
| `vendor/commands/net.landley.toybox` | `toybox` | `https://landley.net/toybox/downloads/toybox-0.8.15.tar.gz` | SHA-256 (upstream publishes no signature or checksum) | 0BSD, `LICENSE` |

### get.sh output

```text
<name> <version> already present
fetching <name> <version>
<name> <version> extracted to <src>
error: <name> <version>: cannot download <url>
error: <name> <version>: bad signature on <archive>
error: <name> <version>: <archive> does not match the pinned SHA-256
error: <src> is on a case-insensitive filesystem; run this via 'make vendor'
```

Errors go to stderr. The helper checks for a case-insensitive filesystem
for every source, before downloading, as the kernel's `get.sh` does
today, and then exits 1 leaving `src/` as it was.

### Pristine check

For each `vendor/*/*/src` with a difference, in path order of the trees:
one line per difference in path order, then its remedy line; then exit 1.
A tree whose release record is missing or can't be read prints only the
last line:

```text
<src>/<path>: added | removed | changed
<src>: not pristine; run 'make distclean' then 'make vendor'
<src>: no release record; run 'make vendor'
```

### Edition layout

```text
commands/                                       dir 0755
commands/net.landley.toybox/                    dir 0755
commands/net.landley.toybox/LICENSE             file 0644
commands/net.landley.toybox/manifest.kdl        file 0644
commands/net.landley.toybox/toybox              file 0755
commands/net.landley.toybox/<applet>            symlink -> toybox (R20)
commands/org.gnu.bash/                          dir 0755
commands/org.gnu.bash/COPYING                   file 0644
commands/org.gnu.bash/bash                      file 0755
commands/org.gnu.bash/manifest.kdl              file 0644
commands/org.gnu.bash/profile                   file 0644
commands/org.gnu.bash/termcap                   file 0644
commands/org.solibre.gui-check/                 dir 0755 (gui-toolchain R45: gui-check file 0755, manifest.kdl file 0644)
commands/org.solibre.init/                      as old R14
commands/org.solibre.sandbox/                   dir 0755
commands/org.solibre.sandbox/manifest.kdl       file 0644
commands/org.solibre.sandbox/sandbox-check      file 0755
fonts/                                          dir 0755 (gui-toolchain R45: each font bundle's folder with its files and manifest.kdl, file 0644)
applications/                                    dir 0755 (toolkit-demo R61: demo.app/ dir 0755 with demo file 0755 and manifest.kdl file 0644)
libraries/                                      dir 0755
libraries/<bundle>/<abi>/                       dir 0755 (gui-toolchain R45: the C++ runtime, FreeType, HarfBuzz, libevdev, mtdev, our libudev, libinput, xkbcommon, libunibreak and SheenBidi, each with its library file 0755, its licence files and manifest.kdl file 0644; libinput's quirks and xkbcommon's keymap data in folders)
libraries/org.solibre.toolkit/0/libsolibre-toolkit.so.0 file 0755 (toolkit-demo R3, with its manifest.kdl file 0644)
libraries/org.solibre.memory/0/manifest.kdl                 file 0644 (Now: app-framework R31: a header-only library, so its manifest alone)
libraries/org.solibre.undo/0/libsolibre-undo.so.0           file 0755 (Now: app-framework R1: with its manifest.kdl file 0644; it needs only musl and libc++)
libraries/org.solibre.app-framework/0/libsolibre-app-framework.so.0 file 0755 (Now: app-framework R7: with its manifest.kdl file 0644; it needs the toolkit, the undo library, file-operations, file-chooser, musl and libc++)
libraries/org.solibre.file-operations/0/libsolibre-file-operations.so.0 file 0755 (Now: file-libraries R24: with its manifest.kdl file 0644; it needs only musl and libc++)
libraries/org.solibre.file-chooser/0/libsolibre-file-chooser.so.0 file 0755 (Now: file-libraries R24: with its manifest.kdl file 0644; it needs the toolkit, file-operations, musl and libc++)
libraries/org.libc.musl/                        dir 0755
libraries/org.libc.musl/1/                      dir 0755
libraries/org.libc.musl/1/COPYRIGHT             file 0644
libraries/org.libc.musl/1/ld-musl-x86_64.so.1   symlink -> libc.so
libraries/org.libc.musl/1/libc.so               file 0755
libraries/org.libc.musl/1/manifest.kdl          file 0644
services/                                       dir 0755
services/org.solibre.display/                   dir 0755 (display-core R47: display-core, device-helper and process-helper file 0755, manifest.kdl file 0644, themes/ dir 0755 with solibre.kdl file 0644)
services/org.solibre.config/                    dir 0755
services/org.solibre.config/config-service       file 0755
services/org.solibre.config/config-probe        file 0755
services/org.solibre.config/manifest.kdl        file 0644
services/org.solibre.pinned-places/                dir 0755
services/org.solibre.pinned-places/pinned-places-service file 0755
services/org.solibre.pinned-places/pinned-places-probe file 0755
services/org.solibre.pinned-places/manifest.kdl file 0644
```

Now: pinned-folders R46 (the pinned-places service's entries).
Now: toolkit-demo R7 and R61 (the libraries entry names libunibreak and SheenBidi; the toolkit's library and the demo's `applications/` folder are in the list).

### Console shell

Arguments: `bash --rcfile <Bash bundle>/profile`. The environment holds
exactly:

| Variable | Value |
| --- | --- |
| `PATH` | `<Bash bundle>:<toybox bundle>` |
| `SHELL` | `<Bash bundle>/bash` |
| `TERM` | `linux` for a console named `tty` followed only by digits, `vt100` otherwise |
| `TMPDIR` | the temp folder |
| `HISTFILE` | empty, so history stays in memory |

`HOME` isn't set. `~` expands to `/`, Bash's fallback when it has no home,
but a bare `cd` prints `bash: cd: HOME not set` and fails, because Bash
binds `HOME` itself only in login shells.

### Shutdown

| Signal | Sent by | Message | `reboot(2)` | Under QEMU `-no-reboot` |
| --- | --- | --- | --- | --- |
| SIGUSR2 | toybox `poweroff` | `init: powering off` | `RB_POWER_OFF` | QEMU exits |
| SIGTERM | toybox `reboot` | `init: rebooting` | `RB_AUTOBOOT` | QEMU exits |
| SIGUSR1 | toybox `halt` | `init: halting` | `RB_HALT_SYSTEM` | QEMU keeps running, halted |

`reboot -f`, `halt -f` and `poweroff -f` call `reboot(2)` themselves,
without init. Other signals reach PID 1 as the kernel's default for it:
ignored.

### Unix paths

The spike confirmed every row against the pinned releases: `strings` over
`libc.so`, `bash` and `toybox`, the string literals of the three sources,
and runs of the booted system.

| Path | Used by | Treatment | Effect |
| --- | --- | --- | --- |
| `/lib/ld-musl-x86_64.so.1` | musl loader location | build option: musl's `--syslibdir` | programs name the loader |
| `<musl bundle>/../etc/ld-musl-x86_64.path`, `/lib:/usr/local/lib:/usr/lib` | loader search path | disabled | never read: `bash` and `toybox` need only `libc.so`, which is the loader itself |
| `/proc/self/exe` | loader `$ORIGIN` search, `dl_iterate_phdr` | disabled | none of the three uses either |
| `/etc/passwd`, `/etc/group`, `/etc/shadow`, `/etc/tcb/<name>/shadow`, `/var/run/nscd/socket` | musl user lookups | disabled | no names: owners show as numbers |
| `/etc/shells`, `/bin/sh`, `/bin/csh` | musl `getusershell` | disabled | it lists names that don't exist |
| `/etc/localtime`, `/usr/share/zoneinfo/`, `/share/zoneinfo/`, `/etc/zoneinfo/` | musl `TZ` | disabled | time is UTC |
| `/etc/resolv.conf`, `/etc/hosts`, `/etc/services` | musl resolver | disabled | name lookups fail; numeric addresses work |
| `/proc/self/fd/<n>` | musl `ttyname`; the `O_PATH` fallbacks of `fexecve`, `fchmod`, `fchmodat`, `fstatat`, `fchdir`, `fchown` | disabled | `ttyname` fails; the fallbacks aren't taken on Solibre's kernel |
| `/proc/self/task/<tid>/comm` | musl `pthread_setname_np`, `pthread_getname_np` | disabled | they fail; none of the three calls them |
| `/bin/sh` | musl `system`, `popen`, `wordexp` | disabled | they fail |
| `/tmp`, `/dev/shm/` | musl `tmpfile`, `tmpnam`, `shm_open`, `sem_open` | disabled | they fail; programs that honour `TMPDIR` use the temp folder |
| `/bin:/usr/bin` | musl `confstr(_CS_PATH)`, Bash `command -p` | build option: configure cache `ac_cv_func_confstr=no` and Bash's `STANDARD_UTILS_PATH` | `command -p` searches `PATH`'s bundles |
| `/usr/local/bin:/bin:/usr/bin` | musl `execvp` with `PATH` unset | Solibre layer: init always sets `PATH` | with `PATH` unset, lookups fail |
| `/dev/ptmx`, `/dev/pts/<n>`, `/dev/tty`, `/dev/log`, `/dev/console`, `/dev/null` | musl `posix_openpt`, `openpty`, `ctermid`, `getpass`, `syslog`, `fmtmsg`, `daemon` | disabled | they fail |
| `/usr/local/bin:…:/sbin:.` | Bash `DEFAULT_PATH_VALUE`, `PATH` when unset | build option, `CPPFLAGS` `-DDEFAULT_PATH_VALUE`, set to the `PATH` value | |
| `/etc/profile`, `~/.bash_profile`, `~/.bash_login`, `~/.profile` | Bash login shells | Solibre layer: shells aren't login shells; `--rcfile` names the profile | `logout` says to use `exit` |
| `~/.bashrc` | nested interactive Bash | disabled | `/.bashrc` is absent, so nothing is read |
| `~/.bash_history` | Bash history | Solibre layer: `HISTFILE` empty | nothing is written to `/` (checked: `/` holds the seven folders after a shell ended) |
| `/etc/inputrc`, `~/.inputrc` | readline | disabled | readline's default bindings |
| `/etc/termcap` | Bash's bundled termcap | build option: `CPPFLAGS` `-DTERMCAP_FILE` set to `<Bash bundle>/termcap`; configure uses the bundled termcap with `--without-curses` | no `TERMCAP` variable is needed |
| `/dev/fd/<n>` | Bash process substitution | build option: configure cache `bash_cv_dev_fd=absent`, and `bash_cv_sys_named_pipes=present` (configure can't test it when cross compiling, and defaults to missing, which would turn process substitution off) | FIFOs in `TMPDIR` |
| `/dev/stdin`, `/dev/stdout`, `/dev/stderr` | Bash redirections | build option: configure cache `bash_cv_dev_stdin=absent` | Bash emulates them |
| `/dev/tcp`, `/dev/udp` | Bash network redirections | none: handled inside Bash | they need the resolver; numeric addresses work |
| `/tmp`, `/var/tmp`, `/usr/tmp`, `.` | Bash here-documents and FIFOs | Solibre layer: `TMPDIR` | |
| `/dev/null` | Bash, stdin of a background job in a non-interactive shell | disabled | Bash prints `cannot redirect standard input from /dev/null` and the job keeps its stdin |
| `/dev/tty` | Bash, when stdin isn't a terminal | disabled | the console shell's fds 0 to 2 are its controlling terminal |
| `/var/mail` | Bash mail check | Solibre layer: the profile unsets `MAILCHECK` | the console shell never checks; a nested interactive `bash` checks a file under `/var/mail`, finds none, prints nothing and creates nothing |
| `/etc/hosts` | Bash `DEFAULT_HOSTS_FILE`, hostname completion | disabled | no hostnames complete |
| `/usr/share/locale` | Bash messages | build option: native language support off | English messages |
| `/bin/sh` | Bash's `SHELL` fallback | Solibre layer: init sets `SHELL` | |
| `/usr/local/lib/bash`, … | Bash `DEFAULT_LOADABLE_BUILTINS_PATH` | build option: `CPPFLAGS` `-DDEFAULT_LOADABLE_BUILTINS_PATH`, set to the Bash bundle | none shipped |
| `/usr/local/share/bashdb/bashdb-main.inc` | Bash `--debugger` | disabled | the option fails |
| `/proc/mounts`, `/proc/partitions`, `/proc/filesystems`, `/etc/fstab` | toybox `mount`, `blkid`, `fstype`, `stat -f` | disabled in part: `mount` with no arguments, `mount -a`, `blkid` and `fstype` with no device fail (`mount` with no arguments checked: `bad /proc/mounts`) | |
| `/proc/self/uid_map`, `/proc/self/gid_map`, `/proc/self/setgroups` | toybox `unshare -U` | disabled in part | `unshare -U` fails |
| `/proc/self/fd/<n>` | toybox `tail -f` on stdin | disabled in part | it fails |
| `/proc/self/attr/fscreate` | toybox `tar` SELinux contexts | disabled in part | `tar` is unaffected without SELinux |
| `/proc/sys/fs/pipe-max-size` | toybox `ulimit -p` | disabled in part | the option fails; Bash's builtin `ulimit` is the one run |
| `/proc/<pid>/task/`, `/sys/devices/system/cpu` | toybox `taskset -a`, `nproc --all` | disabled in part | those options fail |
| `/sys/class/net/<if>/…`, `/proc/net/dev`, `/proc/net/if_inet6` | toybox `ifconfig` with no arguments | disabled in part | listing fails; setting an address works |
| `/sys/block/…` | toybox `nbd_client`, `mount` of a loop device | disabled in part | those options fail |
| `/dev/cdrom`, `/dev/rtc0`, `/dev/mixer` | toybox `eject`, `hwclock`, `mix` default devices | disabled in part | they work given a device option or argument |
| `/dev/stdin` | toybox `insmod -` | disabled in part | the option fails |
| `/dev/tty` | toybox `xargs -o`, `setsid -d` | disabled in part | those options fail |
| `/dev/urandom` | toybox's random fallback | disabled | `getrandom(2)` is used |
| `/etc/passwd`, `/etc/group` | toybox's own name lookups | disabled | names don't resolve; ids work |
| `/etc/resolv.conf` | toybox `host` | disabled in part | `host <name> <server>` works |
| `/bin/sh` | toybox `chroot`, `linux32` default command | disabled in part | they need a command argument |
| `/usr/bin/env` | toybox `file` recognises `#!/usr/bin/env` lines | none | text only |
| `/tmp` | toybox `mktemp` | Solibre layer: `TMPDIR` (checked: files appear in the temp folder) | |
| `/proc/…`, `/sys/…`, `/dev/…`, `/etc/…`, `/var/run/utmp` | the applets in [Disabled applets](#disabled-applets) | disabled: those applets | |

Shims: none. Every path above was handled by a build option, the Solibre
layer or by disabling it, so R23 holds.

### Disabled applets

Confirmed against toybox 0.8.15: the enabled set is its `defconfig`
(242 symbols, 8 of them toybox's own options) minus the rows below. The
applets `sh`, `init`, `getty`, `sulogin`, `passwd`, `lsof`, `fuser`,
`modprobe`, `more` and `users` are not in that `defconfig`, so they stay
off with no row. `reboot`, `halt` and `poweroff` stay: they signal init.

| Applets | Reason |
| --- | --- |
| `oneit`, `login`, `su`, `nologin`, `switch_root`, `pivot_root` | roles Solibre gives its init and a login this milestone lacks |
| `mkpasswd`, `id`, `groups`, `logname`, `whoami` | account lookups and account files |
| `ps`, `top`, `iotop`, `pgrep`, `pkill`, `pidof`, `killall`, `killall5`, `pmap`, `pwdx`, `uclampset`, `vmstat` | read `/proc` |
| `df`, `umount`, `sysctl`, `lsmod`, `modinfo` | read `/proc/mounts`, `/proc/sys`, `/proc/modules`, `/lib/modules` |
| `tty`, `w`, `who`, `logger`, `dmesg` | need `/proc/self/fd`, `/var/run/utmp`, `/dev/log` or `/dev/kmsg` (`dmesg` checked: `/dev/kmsg: No such file or directory`) |
| `watch` | runs its command through `/bin/sh` |
| `acpi`, `lspci`, `lsusb`, `devmem`, `gpiodetect`, `gpiofind`, `gpioinfo`, `gpioget`, `gpioset`, `i2cdetect`, `i2cdump`, `i2cget`, `i2cset`, `i2ctransfer`, `rfkill`, `tunctl`, `ucsicontrol`, `rtcwake`, `losetup`, `openvt`, `chvt`, `deallocvt` | hardware reached only through `/dev`, `/sys` or `/proc` paths |
| `netstat` | reads `/proc/net` |
| `nsenter` | reads `/proc/<pid>/ns` |

### Terminal description

`termcap` holds two entries, `linux` and `vt100`, each with the boolean
`am` and those of the strings `bl`, `cr`, `le`, `nd`, `up`, `ce`, `cl`, `ku`,
`kd`, `kl`, `kr`, `kh`, `@7` and `kD` and the numbers `co` and `li` that
`infocmp -C` gives for that terminal in the build image's ncurses, with
padding removed. `linux` has no `co` or `li` (readline asks the console
for its size), and `vt100` has no `kh`, `@7` or `kD`. Both have
`cl=\E[H\E[J`.

### Smoke test

`scripts/qemu.sh` gains a headless serial option the script can both
read and write; `--serial <file>` stays for the direct boot. The UEFI
boot runs until QEMU exits, an `init: error:` line, `Kernel panic`, or a
failed step. `TIMEOUT` (seconds, default 120) bounds only its wait for
the first prompt: when it runs out, `shell prompt` and every step after it
fail. After the first prompt, the session is bounded only by its steps'
limits. The direct boot keeps `TIMEOUT` as its limit. Each session step sends its input on the serial port, then
waits up to 15 seconds for the next prompt, or the time its row gives; a
step that doesn't see it fails, and the steps after it fail without
sending. `STEP_TIMEOUT` (default 15) and `POWEROFF_TIMEOUT` (default 30)
change the 15- and 30-second limits, for the script's own tests. `QUICK_TIMEOUT` (default 5) changes the 5-second limits of `job control` and `shell restarts`, `JOB_SETTLE` (default 1) the seconds `job control` waits before `^C`, and `SESSION_POLL` (default 0.25) the seconds between two looks at the log; they too are for the script's own tests. Checks look at the
step's output, from its sent line to the next prompt, with carriage
returns and terminal control sequences (`ESC [` … final byte) removed,
except where a check names one. `⏎` is a carriage return, `^X` the
control character, `↑` is `ESC [ A`.

| Label | Sends | Passes when |
| --- | --- | --- |
| `shell prompt` | nothing | a prompt appears |
| `bash 5.3 unpatched` | `echo "$BASH_VERSION"⏎` | a line `5.3.0(1)-release` |
| `runs as uid 0` | `echo "uid $EUID $UID"⏎` | a line `uid 0 0` |
| `environment` | `echo "$PATH\|$TMPDIR\|$TERM\|$SHELL\|${HISTFILE-unset}"⏎` | a line of the [Console shell](#console-shell) values for `ttyS0`, joined by `\|`, ending in an empty `HISTFILE` |
| `ls from toybox` | `type ls⏎` | a line `ls is /system/current/commands/net.landley.toybox/ls` |
| `no /etc` | `ls /etc; echo "status $?"⏎` | a line containing `/etc: No such file or directory`, and a line `status 1` |
| `edition read-only` | `touch /system/current/probe; echo "status $?"⏎` | a line containing `Read-only file system`, and a line `status 1` |
| `process substitution` | `cat <(echo substituted)⏎` | a line `substituted` |
| `job control` | `sleep 30⏎`, 1 second later `^C`, then `echo "status $?"⏎` | a prompt within 5 seconds of `^C`, then a line `status 130` |
| `line editing` | `cho edited`, `^A`, `e`, `⏎` | a line `edited` |
| `history` | `echo recalled⏎`, then `↑⏎` | the second output is a line `recalled` |
| `terminal description` | `^L` | the raw output holds `ESC [ H ESC [ J` |
| `orphans reaped` | a line that starts `sleep 1` in the background of a `bash -c` that exits at once, records its pid `p`, sleeps 3 seconds, then prints `reaped` if `/virtual/processes/<p>` is gone and `not reaped` otherwise (Now: smoke-speed R12) | a line `reaped` |
| `shell restarts` | `exit⏎` | a prompt within 5 seconds |
| `root listing` | `echo $(ls -A /)⏎` | a line `applications components library system users virtual volumes` |
| `console log level` | `read -r level _ </virtual/processes/sys/kernel/printk; echo "level $level"⏎` | a line `level 4` |
| `sandbox` | `(cd "$(mktemp -d)" \|\| exit; /system/current/commands/org.solibre.sandbox/sandbox-check; echo "status $?"; shopt -s dotglob nullglob; f=(*); echo "files ${#f[@]}")⏎` | the six `ok` lines of process-identities' [Sandbox check](../process-identities/spec.md#sandbox-check-cases) in order, then a line `status 0`, then a line `files 0`. Now: seat-helper-split R37. |
| `gui` | gui-toolchain's [Smoke test](../gui-toolchain/spec.md#smoke-test) row, after `sandbox` | as that row says (gui-toolchain R45) |
| `root listing after gui` | as `root listing`, after `gui` | as `root listing` (gui-toolchain R39, R41) |
| `display at scale 1`, `scene shown`, `display identities`, `machine keys off`, `cursor follows`, `relative move`, `button hover`, `button click`, `typing`, `keyboard hotplug`, `frame time`, `idle core`, `display restarts`, `seat restarts`, `display falls back` | display-core's [Smoke test](../display-core/spec.md#smoke-test) rows of those labels, in that order, after `root listing after gui` | as those rows say (display-core R43) |
| `config service`, `config fresh defaults`, `config survives restart`, `config heals`, `config hand edit`, `config migrates` | the config server's [Smoke test](../config-service/spec.md#smoke-test) rows of those labels, in that order, after `display falls back` (Now: smoke-speed R2) | as those rows say (config-service R61) |
| `pinned places reconnect`, `pinned places service` | the pinned-places service's [Smoke test](../pinned-folders/spec.md#smoke-test) rows of those labels, in that order, after `config survives restart` (Now: pinned-folders R46) | as those rows say |
| `root listing after display` | as `root listing`, after the display's rows | as `root listing` (display-core R49) |
| `powers off` | `poweroff⏎` | a line ending in `init: powering off` (the next prompt may come first on that line), and QEMU exits on its own within 30 seconds |

Over the whole UEFI log, five more checks: no line contains
`init: error:`, `init: cannot start a shell`, `init: cannot start the`,
`init: the config service keeps failing`, `init: the pinned-places service keeps failing`, or `no job control`. The
direct boot's `no shell` check passes when no prompt appears in its log. The
smoke test makes a second UEFI boot at scale 2 for `frame time at scale 2`
(display-core R43), and the same five checks run over its log too.
Now: toolkit-demo R71 (that boot also runs the demo's rows, after `frame time
at scale 2` and before `powers off`).

## Quality requirements

- **Q1:** On the user's Apple Silicon Mac, the UEFI smoke boot shows its
  first prompt within 120 seconds, and `make smoke-test` takes under 5
  minutes after an up-to-date `make build`.
  Now: desktop Q5: under 7 minutes (420 seconds); the base commit's run,
  timed before the change, took 267 seconds.
- **Q2:** A new prompt appears within 3 seconds of `exit` in a shell that
  ran for more than a second.
- **Q3:** `scripts/check` and the full `scripts/audit` pass, including
  Mull's 80% bar for every C test program, the 80% gcovr branch floor,
  shell coverage and trivy; no floor or limit is lowered. The new init
  behaviour (R25 to R35, R42) is covered by step tests against the fakes,
  including spawn, respawn, reaping and the shutdown order.
  Now: mutation-scope R26.
- **Q4:** The build image builds for `linux/amd64` and `linux/arm64`, and
  every R16 tool runs in both; a full `make build` is verified on arm64.
- **Q5:** Every new or changed file passes the gate's linters: new Bash
  and SH files, the profile included, follow their guides, and file kinds
  with no guide (the toybox config, the termcap file, the signing keys) go
  on the gate's `# No guide` line.

## Constraints

- **Vendor rule:** no file under `vendor/*/*/src` is edited, patched or
  `sed`-ed, and no file a vendor `configure` or `make` generates is edited
  afterwards, such as Bash's `pathnames.h`. A dependency is adapted only
  through upstream build options, then the Solibre layer, then a shim.
- **Zero legacy directories** and **incremental builds** as the old spec
  says (old R38).
- **Init:** C99, static, on the container's glibc. Steps reach Linux only
  through `sys/`; fork, wait, signals and the terminal calls are new
  `sys/` edges with fakes in `src/commands/org.solibre.init/tests/fakes/`. The step
  import allowlist (`STEP_LIBC_FNS`) doesn't grow. Every path init uses
  comes from `paths.h` (old R8), and the Makefile types no hierarchy path
  (old R9).
- **Toolchain:** the three sources build in the container with
  `x86_64-linux-gnu-gcc`; Bash and toybox link through musl's own
  `musl-gcc` wrapper.
- **Host:** QEMU 11.1 from Homebrew and Bash 4.4 or later, as now.

## Assumptions

- Unattended decision: the temp folder is
  `/virtual/runtime/machine/org.gnu.bash`, a hierarchy path that needs no
  account name. Not chosen: `/virtual/runtime/users/{user}/temp` with an
  invented user name; a new machine-wide temp path in `paths.kdl`.
- Unattended decision: console shells are interactive, non-login shells
  reading the profile through `--rcfile`, because a login shell's system
  profile is Bash's unconfigurable `/etc/profile` and its own profile
  needs a home. Not chosen: a login shell reading no profile; `HOME` set
  to the Bash bundle.
- Unattended decision: `HOME` is unset. `~` expands to `/` through Bash's
  fallback, but a bare `cd` fails with `HOME not set`, because Bash binds
  `HOME` itself only in login shells (the spike found this), while
  `cd <dir>` works. Not chosen: `HOME=/` in the profile; `HOME=/` from
  init.
- Unattended decision: `HISTFILE` is empty in the environment, so nested
  shells write no history either. Not chosen: `unset HISTFILE` in the
  profile only; a history file under `/library/state`.
- Unattended decision: `PATH` lists the Bash and toybox bundles only, so
  the init isn't run by mistake. Not chosen: every command bundle.
- Unattended decision: `TERM` is `linux` on VTs and `vt100` on the
  serial port. Not chosen: `xterm` or `vt220` on serial.
- Unattended decision: the profile only unsets `MAILCHECK`; the prompt is
  Bash's default. Not chosen: a custom prompt.
- Unattended decision: a start failure gives the console up, and a shell
  that ends is restarted at most once a second. Not chosen: retrying
  failed starts; giving up after several quick exits.
- Unattended decision: shutdown sends SIGTERM and SIGHUP (interactive
  Bash ignores SIGTERM), waits 3 seconds, then SIGKILL. Not chosen: no
  grace period; a longer one.
- Unattended decision: init prints nothing when a shell starts or ends,
  and its start-failure line has no `error:` label, as it isn't a boot
  failure. Not chosen: a line per start and exit.
- Unattended decision: the consoles are read once, when the edition init
  starts. Not chosen: reading the active file again at each restart.
- Unattended decision: a console name of 32 bytes or more is ignored
  without a message (Linux's names are far shorter). Not chosen: a
  `cannot start a shell` line for it; a longer name buffer.
- Unattended decision: the enabled applets are the pinned release's
  `defconfig` set minus the disabled ones (R11), and the config lists each
  explicitly, so an upgrade adds no command silently. Not chosen:
  generating the config from `defconfig` at build time; adding `pending`
  or example applets such as `vi` or `bc`.
- Unattended decision: an applet with only some options broken stays
  enabled, with the options recorded (R24). Not chosen: disabling every
  applet that touches a legacy path.
- Unattended decision: toybox builds against the vendored kernel's UAPI
  headers, installed into `build/obj` by the kernel's `headers_install`.
  Not chosen: Ubuntu's `linux-libc-dev`; disabling the applets that need
  them.
- Unattended decision: `get.sh` checks upstream's signature on every
  fetch against a committed key, and toybox, which publishes no signature
  or checksum as far as known, relies on the pinned SHA-256 alone. The
  kernel gains no signature check. Not chosen: checking signatures by
  hand at upgrade only; adding the kernel's `sha256sums.asc` check.
- Unattended decision: the pristine check runs in the audit, against the
  release record. Not chosen: a gate check, which has no vendor sources;
  downloading the release again.
- User decision: `make run`'s serial port is `-serial mon:stdio` (R36), so
  Ctrl-C on the terminal reaches the guest and interrupts a running command
  in the serial shell, and the window shows the display, not a shell
  (display-core R52). Ctrl-A then X quits QEMU, or closing the window does.
  Not chosen: `-serial stdio`, where Ctrl-C quits QEMU and `make run` can't
  interrupt a running command.
- Unattended decision: `halt` leaves QEMU running, halted, and isn't in
  the smoke test; `reboot` ends QEMU under `-no-reboot`. Not chosen: a
  smoke check for each.
- Unattended decision: musl's ABI major is `1`, after its loader's
  `.so.1`.
- `BASH_VERSION`'s `(1)` is Bash's build counter, so R10 requires Bash
  to be linked once per build tree, never relinked in place.
- Settled by the spike, Bash: the guarded macros `DEFAULT_PATH_VALUE`,
  `STANDARD_UTILS_PATH`, `DEFAULT_LOADABLE_BUILTINS_PATH` (`config-top.h`)
  and `TERMCAP_FILE` (`lib/termcap/termcap.c`) are all set through
  `CPPFLAGS`. The cache names are `bash_cv_dev_fd`, `bash_cv_dev_stdin`,
  `bash_cv_sys_named_pipes` (configure defaults it to missing when cross
  compiling, which would disable process substitution), `bash_cv_getcwd_malloc`
  and `ac_cv_func_confstr`. With no curses library, `--without-curses` makes
  configure use the bundled termcap. Bash 5.3 builds on musl with
  `--without-bash-malloc --disable-nls` and no other change; cross mode is
  forced on both architectures with `--build=<machine>-pc-linux-gnu`
  `--host=x86_64-linux-musl`. `BASH_VERSION` is `5.3.0(1)-release`, and a
  rebuild in a fresh tree is byte-identical.
- Settled by the spike, history and terminal: an empty `HISTFILE` writes
  nothing (`/` holds the seven folders after a shell ended); readline 8.3
  prints `ESC [ ? 2004 h` before every prompt, which the session's escape
  stripping removes, and a prompt may be followed by kernel messages, so a
  step waits for the prompt text anywhere in its output.
- Settled by the spike, musl and keys: musl's latest release is 1.2.6
  (1.2.5 is the one before); its loader derives
  `<musl bundle>/../etc/ld-musl-x86_64.path` from its own path and never
  reads it for `libc.so`; `/proc/self/fd` is used by `ttyname` and by
  fallbacks only. The key fingerprints are confirmed against upstream: musl's
  `8364 8929 0BB6 B70F 99FF DA05 56BC DB59 3020 450F` (musl.libc.org/musl.pub;
  the 1.2.6 `.asc` verifies) and Bash's `7C01 35FB 088A AF6C 66C6 50B9 BB58
  69F0 64EA 74AB` (the GNU keyring; the 5.3 `.sig` verifies; a 1024-bit DSA key
  that gpg 2.4 accepts).
- Settled by the spike, toybox: the latest release is 0.8.15. Upstream
  publishes no `.asc`, `.sig` or checksum file (every guess is a 404), so
  the pinned SHA-256 stands alone. It does not re-execute itself through
  `/proc/self/exe`: its `defconfig` sets `TOYBOX_FORK`. It builds with
  `HOSTCC=gcc` for its host tools and `STRIP=x86_64-linux-gnu-strip`, with
  `allnoconfig` taking our config. `toybox` runs through `libc.so` in the
  arm64 build container (Docker's amd64 emulation), so R20 stands as
  written.
- Settled by the spike, QEMU and init: `-serial pipe:` works on macOS (both
  FIFOs open without blocking, bytes flow both ways, the reader ends at
  QEMU's exit); the active consoles file reads `ttyS0 tty0`; a headless
  boot has `tty1`; `TIOCSCTTY` succeeds on `tty1` while init holds `tty0`
  write-only and on `ttyS0`; blocked shutdown signals and `SIGCHLD` reach
  PID 1 through `sigtimedwait` (the signals read as unblocked in
  `/virtual/processes/1/status` while it waits). The `TERMCAP` fallback was
  not needed, so [Console shell](#console-shell) keeps five variables.
- Settled by the spike, kernel: `config/kernel.config` gains
  `# CONFIG_DEBUG_STACK_USAGE is not set`, because the kernel printed
  `<command> (<pid>) used greatest stack depth` lines onto the shells'
  consoles after every command.
- `config/kernel.config` changes only where the spike found it needed (the
  last bullet above).

## Open questions

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-10 | R14 | Split build inputs, which recompile, from the copied files (`manifest.kdl`, `profile`, `termcap`), which only restage their bundle; named each component's settings file; the test covers both. | design draft |
| 2026-11-10 | R32, R34 | Requests are handled and children reaped only until a boot failure; said what a shutdown request does after one. | design draft |
| 2026-11-10 | Assumptions | Marked the `TERMCAP` fallback and R20's `generated/instlist` fallback as spike risks. | design draft |
| 2026-11-10 | R33 | The idle after `reboot(2)` returns reaps nothing and ignores shutdown requests, as after a boot failure. | spec-reviewer 1 (spec-3) |
| 2026-11-10 | Vendored sources, Assumptions | Pinned musl 1.2.6 and toybox 0.8.15 in the table; settled every spike risk (pins, key fingerprints, toybox has no signature or checksum, Bash macros and cache names, QEMU pipe, `TIOCSCTTY`, `sigtimedwait`, empty `HISTFILE`, bracketed paste, toybox through `libc.so` on arm64) and listed the kernel config change. | spike (console-shell) |
| 2026-11-10 | Unix paths, Disabled applets | Filled both tables from the `strings`/source sweep and runs of the booted system: added the musl, Bash and toybox paths the first list lacked, split toybox's partial breakage per option, and replaced the guessed disabled list with the real one for toybox 0.8.15 (`dmesg` added: it needs `/dev/kmsg`). Shims: none. | spike (console-shell), R22 to R24 |
| 2026-11-10 | Console shell | A bare `cd` prints `HOME not set`: Bash binds `HOME` itself only in login shells; `~` still gives `/`. | spike: found by running `cd` in the booted shell. |
| 2026-11-10 | Terminal description | `linux` has no `co` or `li` and `vt100` no `kh`, `@7` or `kD` in ncurses' database, so the entries hold only the capabilities `infocmp -C` gives. | spike |
| 2026-11-10 | R41 | New: init's messages reach a console after its shell ended, by reopening a hung-up descriptor. | spike: `init: powering off` never reached a serial port whose shell had exited, because the end of a session hangs the terminal up for every open descriptor. |
| 2026-11-10 | R14 | The acceptance test names each pinned version's stamp with `make -W` instead of touching it, as the vendor volumes are read-only, and covers all four pins. | spec-reviewer 3 (spike-1) |
| 2026-11-10 | Smoke test | Named `STEP_TIMEOUT` and `POWEROFF_TIMEOUT` with their defaults; a step waits the time its row gives where it gives one. | spec-reviewer 4 (spike-1) |
| 2026-11-10 | Pristine check | Said the output is per tree, in argument order, and that a missing or unreadable record prints only its remedy line. | spec-reviewer 7 (spike-1) |
| 2026-11-10 | R2, R3, Pristine check | A record that can't be read counts as none, so `make vendor` fetches again and the pristine check's `make vendor` remedy works. | spec-reviewer 8 (spike-1) |
| 2026-11-10 | R22 | A string that never reaches the filesystem needs no treatment, written `none`. | spec-reviewer 9 (spike-1) |
| 2026-11-10 | R41 | Dropped the history sentence; the row above holds it. | spec-reviewer 10 (spike-1) |
| 2026-11-10 | Smoke test | `powers off` accepts a prompt before `init: powering off` on its line, as nothing orders init's write against Bash's next prompt. | bug-reviewer 2 (spike-1) |
| 2026-11-10 | Assumptions | The `HOME` decision names the options not chosen as `HOME=/` in the profile and `HOME=/` from init, and says `cd <dir>` works. | main agent's unattended decision (spike-1) |
| 2026-11-10 | R4 | An empty pinned fingerprint, or a key file holding anything but the one pinned primary key, is a bad signature, found after the download, with the `bad signature` line. | security-reviewer 1 (spike-1); spec-reviewer 1 (spec-4) |
| 2026-11-10 | Pristine check | The trees are every `vendor/*/*/src`, in path order, not argument order; "can't be read" refers to the record. | spec-reviewer 3 (spec-4) |
| 2026-11-10 | R27, Assumptions | A console name of 32 bytes or more is ignored without a message and still counts among the first 8, as the spike's init does. | spec-reviewer 11 (spike-2) |
| 2026-11-10 | Definitions | A console is a name R27 keeps, so an ignored name of 32 bytes or more gets none of init's messages. | spec-reviewer 1 (spec-6) |
| 2026-11-10 | Smoke test | Named `QUICK_TIMEOUT`, `JOB_SETTLE` and `SESSION_POLL` as settings for the scripts' own tests, with their defaults. | spec-reviewer 2 (rebuild-2) |
| 2026-11-10 | R25, R42, Smoke test | New: init lowers the kernel's console log level to 4 before the shells start, and the smoke test checks it. | The user: the info line `clocksource: Watchdog remote CPU 1 read timed out` landed on the first Bash prompt's line in the window. |
| 2026-11-11 | Edition layout, Smoke test | Added the sandbox bundle's entries and the `sandbox` row. | process-identities R23 |
| 2026-11-12 | Edition layout, Smoke test | Added the GUI toolchain's bundles' entries and the `gui` row. | gui-toolchain R45 |
| 2026-11-12 | Smoke test | Added the `root listing after gui` row, which lists `/` again after `gui`. | gui-toolchain R39, R41 |
| 2026-11-13 | R25 | The init starts the display's helper and core, and a shell on each console but `tty1`, whose shell waits for a display failure. | display-core R52, R32, R35 |
| 2026-11-13 | R27 | The shell for `tty1` waits for the display. | display-core R52, R32, R35 |
| 2026-11-13 | R28 | No shell holds `tty1` while the display runs. | display-core R52, R35 |
| 2026-11-13 | R30 | `tty1` counts as not given up until a display failure. | display-core R52, R36 |
| 2026-11-13 | R36 | The window shows the display, and the shell on `tty1` only after a display failure. | display-core R52, R35 |
| 2026-11-13 | Out of scope | The Ctrl-Alt-Del line says the display's R59 turns the key off. | display-core R52, R59 |
| 2026-11-13 | Edition layout | Added the display's bundle's entries. | display-core R52, R47 |
| 2026-11-13 | Smoke test | Added the display's rows, from display-core's Smoke test, after `root listing after gui`, the `root listing after display` row, and `init: cannot start the` to the whole-log checks. | display-core R52, R43, R49 |
| 2026-11-13 | R40, Assumptions | The README says the Bash prompt is on the serial terminal, while the window shows the display; the Ctrl-C known limit says `make run` can't interrupt a running command, as the window has no shell. | display-core R51, R52 |
| 2026-11-13 | R36, R40, Assumptions | `make run` uses `-serial mon:stdio`: Ctrl-C reaches the guest and Ctrl-A then X quits QEMU; the Ctrl-C known limit is replaced by a User decision entry. | display-core R51, R52, decided by the user. |
| 2026-11-13 | Smoke test | The whole-log checks also run over the second UEFI boot, display-core R43's `frame time at scale 2`. | display-core R52, rebuild-1 spec-reviewer 8. |
| 2026-11-19 | see Now lines | The requirements that name the seat helper gain `Now: seat-helper-split ...` lines, as that spec's Requirement map says. | seat-helper-split R32. |
| 2026-11-15 | R25, Edition layout | Init starts the config server before the seat helper; the layout gains the config bundle's entries. | config-service R71. |
| 2026-11-16 | Smoke test | The smoke test gains the config server's rows, after the display's, and the whole-log check `init: the config server keeps failing`. | config-service R71. |
| 2026-11-23 | Edition layout | The libraries entry names libunibreak and SheenBidi, with a `Now: toolkit-demo R7` line. | toolkit-demo R7, R68. |
| 2026-11-26 | Smoke test | The second boot's paragraph gains a `Now: toolkit-demo R71` line for the demo's rows. | toolkit-demo R68 (build batch 7, entry 7.3). |
| 2026-11-27 | Edition layout | The list gains the `applications/` folder with `demo.app/`, and the toolkit's library under `libraries/`; the `Now:` line cites toolkit-demo R61. | toolkit-demo R68 (rebuild-1 project-docs-reviewer 1). |
| 2026-11-28 | Q1 | The `make smoke-test` limit becomes 7 minutes, with a `Now: desktop Q5` line; the base commit's timed run was 267 seconds. | desktop Q5, R67 (rebuild-1 entry 1). |
| 2026-12-12 | Q3 | Q3 gains `Now: mutation-scope R26.` (the audit no longer runs shell coverage) | mutation-scope R27 |
| 2026-12-13 | R13, R16, R39 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | Smoke test rows | The `orphans reaped` row gains `Now: smoke-speed R12.` and the config rows' row `Now: smoke-speed R2.` | smoke-speed smoke-speed R15. |
| 2026-12-13 | Scope, R11, R14, R19, Constraints | Paths moved by source-layout. Renamed by source-layout. R19 gains `Now: source-layout R26.` (a library's manifest also holds its library node). | source-layout R14, R25, R36, R39. |
| 2026-12-21 | R25, Edition layout, Smoke test | Init starts the pinned-places service after the config service's; the layout gains its bundle's entries; the smoke test gains its two rows after `config survives restart` and the whole-log check `init: the pinned-places service keeps failing`. | pinned-folders R23, R46. |
| 2026-12-21 | Edition layout | The layout gains the file-operations library's entry, with a `Now: file-libraries R24` line. | file-libraries R24. |
| 2026-12-22 | Edition layout | The layout gains the file-chooser library's entry, with a `Now: file-libraries R24` line. | file-libraries R24. |
| 2026-12-24 | Edition layout | The layout gains the memory library's entry, its manifest alone, with a `Now: app-framework R31` line. | app-framework R26, R31. |
| 2026-12-24 | Edition layout | The layout gains the undo library's entry, with a `Now: app-framework R1` line. | app-framework R1, R26. |
| 2026-12-24 | Edition layout | The layout gains the app framework's entry, with a `Now: app-framework R7` line. | app-framework R7, R26. |
