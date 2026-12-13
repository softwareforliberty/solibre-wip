# Design: Solibre filesystem hierarchy and first boot into it

## Kind of software

Two kinds, each with its guide:

- **OS components** (the OS components guide): the early-boot
  stage and the edition init are PID 1 programs in the boot path. They get a
  core of pure logic, thin Linux edges and a `main` per program.
- **Build tooling** (the rules for all software, scaled to a script): the
  paths generator, the Makefile, the disk-assembly script, the QEMU launcher
  and the smoke test. Each keeps its logic apart from its I/O.

## Approach

`config/paths.kdl` is the one source of hierarchy paths. A Python generator
turns it into `paths.h` for C and `paths.mk` for make. Nothing else types a
hierarchy path: the C code joins kernel-defined relative names onto
`paths.h` bases, and shell scripts get their paths from make as arguments.
The container builds the kernel out of tree with every vendor `src/` mounted
read-only. It then builds the two init programs, the initramfs, the erofs
edition image and the UKI, and puts the disk together from files with
`mkfs.vfat` and `mcopy`, `mkfs.btrfs --rootdir`, `sfdisk` and `dd`, so it
needs no root, loop devices or mounts. A manifest of input hashes gates
`build/solibre.img`, so the disk is only rebuilt when an input's content
changes. On the host, one launcher script builds every QEMU command line,
for `make run`, `make run-direct` and the smoke test alike.

The early-boot stage follows the classic `switch_root` sequence: it mounts
the main partition at the initramfs's `/volumes`, mounts into it, moves the
`/virtual` mounts in, deletes the initramfs, moves the main partition onto
`/` and execs the edition init.

Alternatives considered. Each is an unattended decision, with the options
not chosen:

- **Main-partition mount point:** the initramfs's `/volumes`, a declared
  hierarchy path that nothing else uses before the switch. Not chosen: a
  `/newroot` directory, which R15 forbids; an instance such as
  `/volumes/solibre-main`, which isn't a declared path; and the new mount
  API's detached trees (`fsmount`, `move_mount`), which need no mount point
  but leave more to prove.
- **Generator layout:** `tools/pathgen/`, outside `src/`, because it's a
  build tool and `src/` mirrors what ships. Not chosen: a
  `src/<kind>/org.solibre.paths/` bundle.
- **Disk assembly:** a POSIX sh script run by one make rule. Not chosen:
  `systemd-repart --offline`, which is declarative but hides the exact
  offsets and names of [Disk image](spec.md#disk-image); and loop devices,
  which R12 forbids.
- **R20 gate:** a content manifest written only when it changes. Not
  chosen: make's timestamps alone, which rebuild on a `touch`; and rebuilding
  every time.
- **R11:** every container target runs `docker build --quiet` first, which
  takes about a second when the cache is warm. Not chosen: a stamp file,
  which `git checkout` and a deleted image both fool; and a label holding
  the Dockerfile's hash, which needs `shasum` on the host.
- **Build-wide constants:** the Makefile owns them. `EDITION` comes from
  `config/boot.cmdline`, and `INIT_BUNDLE` is the name of
  `src/commands/org.solibre.init/`. The partition names are set there too. They reach
  C as `-D` macros and scripts as arguments. Not chosen: a second copy in a
  C header.
- **x86_64 systemd-boot and stub:** on both architectures, download the
  amd64 `systemd-boot-efi` `.deb` from the Ubuntu archive, check its
  checksum and extract it with `dpkg-deb -x` into `/opt/systemd-boot-x64`.
  Not chosen: apt multiarch, which on arm64 needs extra amd64 sources; and
  apt on amd64 with a download on arm64, which is two code paths.

## Components

### Paths source: `config/paths.kdl`

- **Job:** declares each path in [The tree](spec.md#the-tree) once (R3), as
  `dir` and `file` nodes with explicit ids.
- **Depends on:** nothing.
- **Interface:** the format in [Paths files](spec.md#paths-files).

### Paths generator: `tools/pathgen/`

- **Job:** validates `paths.kdl` and writes `paths.h` and `paths.mk` (R6,
  R7).
- **Depends on:** the Python standard library and `tools/kdlnodes/`, the
  one place that uses the KDL library.
- **Interface:**
  - `tree.py` (core): `PathEntry(name, path, c_format)`, a frozen
    dataclass, and the `RawNode` it checks, imported from
    `tools/kdlnodes/nodes.py`.
    `c_format` is the path with each placeholder written as `%s`, or `None`
    when it has none, so `tree` alone knows the placeholder syntax.
    `build_entries(nodes: Sequence[RawNode]) -> list[PathEntry]` checks
    nodes in document order, applying each node's checks in the order of
    the error table, and raises `PathsError(path, problem)` at the first
    one that fails. It also defines `PathgenError`, the base of every
    exception the package raises.
  - `render.py` (core): `render_header(entries) -> str` and
    `render_make(entries) -> str`.
  - `kdlnodes.parse` (edge, in `tools/kdlnodes/`): `parse(text: str) ->
    tuple[RawNode, ...]`, which raises `KdlInputError(message)` with the
    parser's message.
  - `__main__.py`: `python -m tools.pathgen <input> <header> <fragment>`. It
    renders both outputs before writing either, writes each to a temporary
    file in the same directory and renames it into place, and exits 0. On an
    error it prints `<input>: <path>: <problem>`, or `<input>: <message>`,
    exits 1 and writes nothing.

### Boot command line: `config/boot.cmdline`

- **Job:** holds the boot command line once, for the UKI, `EDITION` and the
  direct boot.
- **Depends on:** nothing.
- **Interface:** exactly one line, the boot command line, with words
  separated by single spaces and a trailing newline. The Makefile's
  build constants own it: they read it with `$(shell cat …)` and set
  `EDITION` to the value of the last `solibre.edition=` word, using
  `filter`, `patsubst` and `lastword`. The UKI's `cmdline` file is the
  line without its newline (R16).
  `qemu.sh` reads it verbatim from `--cmdline-file`, stripping only the
  newline.

### Repository layout: `src/` and `src/commands/org.solibre.init/manifest.kdl`

- **Job:** R1 and R2. The init's sources move from `src/init/` to
  `src/commands/org.solibre.init/` with `git mv`, and `manifest.kdl` holds one KDL
  comment saying the manifest format is designed later.
- **Depends on:** nothing.
- **Interface:** every directory directly under `src/` is a bundle id, as
  the spec defines it.

### Init core: `src/commands/org.solibre.init/core/`

- **Job:** the init's pure logic, with no I/O. It works on caller buffers
  and fixed bounds, and never allocates.
- **Depends on:** the C standard library only.
- **Interface** (each returns 0 or a negative errno, unless noted):
  - `cmdline.h`: `cmdline_edition(const char *cmdline, char *id, size_t size)`
    returns `CMDLINE_OK`, `CMDLINE_NO_EDITION` or `CMDLINE_INVALID`, taking
    the last `solibre.edition=` (R22). On `CMDLINE_INVALID` it leaves the
    bad value in `id`. `cmdline_edition_id_valid(const char *)`, and
    `cmdline_args_poweroff(int argc, char **argv)`.
  - `efivar.h`: `efivar_utf8(const unsigned char *raw, size_t len, char *out, size_t size)`
    skips the 4-byte attribute header and decodes UTF-16LE up to the NUL. It
    returns `-EILSEQ` for invalid UTF-16 (R23).
  - `partitions.h`:
    `partitions_find(const struct part *v, size_t n, const char *name, size_t *index)`
    returns `PART_FOUND`, `PART_MISSING` or `PART_DUPLICATE`, and
    `partitions_list(v, n, name, char *out, size_t size)` lists the
    duplicates (R24). `struct part` holds `dev[32]` and `name[72]`.
    `partitions_parse_uevent(const char *text, struct part *p)` fills it
    from a uevent file's `DEVNAME=` and `PARTNAME=` lines, and returns
    `-ENOENT` when either is missing, so the edge skips that device.
  - `words.h`: `words_split(char *text, const char **out, size_t cap, size_t *n)`
    splits a buffer in place on spaces, tabs and newlines, for the active
    consoles file, and returns `-E2BIG` past `cap`.
  - `listing.h`: `listing_line(char *out, size_t size, const char *dir, const char **names, size_t n)`
    sorts by byte value with `strcmp`, skipping `.` and `..` (R29).
  - `mounttab.h`: `mounttab_parse(char *line, struct mount_entry *e)` takes
    the mount point, decoding `\040`-style escapes, the type, and `ro` or
    `rw` from the first option (R30).
  - `path.h`: `path_join(char *dst, size_t size, const char *dir, const char *name)`
    and `path_cat(char *dst, size_t size, const char *prefix, const char *path)`,
    which return `-ENAMETOOLONG` on truncation.

### Init edges: `src/commands/org.solibre.init/sys/`

- **Job:** the thin Linux side. Each edge returns a negative errno and
  doesn't print, apart from `console` and `pid1`.
- **Depends on:** the core, `<solibre/paths.h>`, libc and Linux headers.
- **Interface:**
  - `console.h`: `struct console` holds up to 8 fds and starts with fd 1.
    `console_open_active(struct console *)` reads the active consoles file
    (`class/tty/console/active` under `SOLIBRE_PATH_VIRTUAL_KERNEL`) with
    `files_read`, splits it with `words_split` and opens each name under
    `SOLIBRE_PATH_VIRTUAL_DEVICES`, falling back to fd 1 if it gets none.
    `console_say(const struct console *, const char *fmt, ...)` writes
    `init: <text>\n` to every fd.
  - `pid1.h`: `struct pid1 { struct console con; bool poweroff; }`.
    `pid1_fail(const struct pid1 *, fmt, ...)` prints `init: error: …` and
    then calls `pid1_finish`. `pid1_finish(const struct pid1 *)` syncs and
    powers off when `poweroff` is set, and otherwise idles in `pid1_idle`.
    Both are `noreturn`. This is the boot failure, defined in one place.
    `pid1_exec(const char *path, char *const argv[])` returns the negative
    errno when the exec fails (R28), and `pid1_uname(struct utsname *)`
    returns 0 or a negative errno (R32), and `pid1_sleep_ms(unsigned ms)`
    waits between R24's partition scans, so the steps make no system call
    themselves.
  - `files.h`: `files_read(const char *path, char *buf, size_t size)`
    reads a small file, and `files_names(const char *path, char *pool, size_t pool_size, const char **names, size_t cap, size_t *n)`
    lists a directory into a fixed pool. `files_exists(const char *path)`
    returns 0 or a negative errno. `files_probe_create(const char *dir, const char *name)`
    returns 0 when it created the file, which it then removes, or the
    create's negative errno (R31).
  - `blockdev.h`: `blockdev_scan(struct part *v, size_t cap, size_t *n, char *failed, size_t size)`
    reads each device's `uevent` file in the block devices folder
    (`class/block` under `SOLIBRE_PATH_VIRTUAL_KERNEL`) with `files_read`
    and parses it with `partitions_parse_uevent`. It returns `-E2BIG` when
    more than `cap` partitions remain, passes on the listing's error, and on
    either names the folder in `failed`, so only `blockdev.c` builds it. It
    calls `blockdev_scan_dir(dir, …)`, which does the same for any folder,
    so a native test can scan a temporary directory.
  - `efi.h`: `efi_loader_entry(char *out, size_t size, int *err)` mounts
    efivarfs read-only, reads `LoaderEntrySelected-4a67b082-…`, decodes it
    with the core and unmounts again. It returns `EFI_NOT_UEFI` when
    `firmware/efi` is missing, `EFI_ENTRY` with the value in `out`,
    `EFI_NO_ENTRY` when the read or the decode fails, `EFI_MOUNT_FAILED` or
    `EFI_UNMOUNT_FAILED`. The last three set `*err` to the negative errno.
    The early-boot steps decide that the first and third print `none` and
    the last two are boot failures. `efi_vars_dir(char *out, size_t size)`
    fills in the efivarfs mount point, which only `efi.c` builds, and the
    steps name it in R23's messages.
  - `rootfs.h`: `rootfs_mount`, `rootfs_mkdir_parents(path, 0755)`,
    `rootfs_move_mount(from, to)`,
    `rootfs_delete_initramfs(char *failed, size_t size)`, and
    `rootfs_switch_to(const char *newroot)`.
    `rootfs_delete_initramfs` deletes everything under `SOLIBRE_PATH_ROOT`
    by calling `rootfs_delete_below(dir, failed, size)`, which does the same
    for any folder, so a native test can walk a temporary directory. The
    walk does not cross into another device. It is iterative, using
    `openat` and `unlinkat`, holding a fixed stack of 16 directory fds, and
    returns `-ELOOP` for a directory deeper than that. It names the path it
    failed on in `failed`. `rootfs_switch_to` does `chdir`, an `MS_MOVE`
    onto `SOLIBRE_PATH_ROOT`, `chroot(".")` and `chdir(SOLIBRE_PATH_ROOT)`.
    A failure reports the path it failed on.
  - Shared `-D` macros from the Makefile: `SOLIBRE_INIT_BUNDLE`,
    `SOLIBRE_INIT_COMMAND`, `SOLIBRE_MAIN_PARTNAME` and
    `SOLIBRE_BOOT_PARTNAME`.

### Programs: `early-boot.c`, `edition-init.c` and `steps/`

- **Job:** each wires the edges together and runs its sequence, turning
  each failure into the spec's boot-failure text. The message texts live
  only in `steps/`.
- **Depends on:** `sys/` and the core. The steps reach Linux only through
  `sys/`, so the tests can link them against fake edges.
- **Interface:**
  - `early-boot.c` and `edition-init.c` hold only `main(argc, argv)`, which
    fills in its `struct boot` or `struct session` and calls `boot_run` or
    `session_run`.
  - `steps/early-boot-steps.h` declares `struct boot`, each step as a
    `void boot_<name>(struct boot *)` the step tests call one at a time, and
    `boot_run`, which walks a `static const` table of them, so every
    function stays under lizard's limits. `struct boot` holds the `struct pid1`, the
    edition id, the main and boot partition devices, found by one scan, and
    the staging prefix. `steps/edition-init-steps.h` declares
    `struct session`, which holds the `struct pid1` and the edition id, each
    step as a `void session_<name>(struct session *)`, and `session_run`.
  - `steps/edition-id.h`: `edition_id_read(const struct pid1 *, char *id, size_t size)`
    reads the kernel command line and fails with the R22 texts. Both
    programs call it.
  - Mount flags: proc and sysfs `nosuid,nodev,noexec`, devtmpfs
    `nosuid,noexec`, the runtime tmpfs `nosuid,nodev`, the boot partition
    read-only, `nosuid,nodev,noexec` with `fmask=0077,dmask=0077`,
    efivarfs read-only and `nosuid,nodev,noexec`, and the edition image
    read-only and `nodev`. R30 prints only the first option,
    so its lines don't change.

### Kernel configuration: `config/kernel.config` and `scripts/check-kconfig.sh`

- **Job:** the R13 options. Then a check that every line of the fragment
  appears in the merged `.config`, so a setting that didn't take fails the
  build.
- **Depends on:** the kernel's `merge_config.sh`.
- **Interface:** `check-kconfig.sh <fragment> <config>` exits 1 and names
  the first line that's missing.

### Build: the Makefile's internal section, and `scripts/`

- **Job:** the graph from the vendor sources to `build/` (R5, R6, R13 to
  R20).
- **Depends on:** `paths.mk`, which it includes only when an internal
  (`_`-prefixed) goal runs, so the host never needs Python.
- **Interface and rules:**
  - The internal section sits inside an `ifneq` on `MAKECMDGOALS` having an
    internal (`_`-prefixed) goal, so the host's GNU Make 3.81, which can't
    parse grouped targets, never reads it.
  - The standard header: `.DELETE_ON_ERROR`, `.SUFFIXES:`, `SHELL := /bin/sh`
    and `.SHELLFLAGS := -eu -c`.
  - Paths: a grouped rule `paths.h paths.mk &: config/paths.kdl $(PATHGEN_SRCS)`.
    The objects' `-MMD -MP` dependencies pick up `paths.h` (and give each
    header a phony target, so a header gone with a branch switch doesn't
    stop make), and make restarts
    when `paths.mk` changes. Both outputs are `.PRECIOUS`, so
    `.DELETE_ON_ERROR` leaves them in place when the generator fails (R7).
  - Kernel: `.config` comes from running `x86_64_defconfig kvm_guest.config`,
    then `merge_config.sh -m -O .` from inside `build/obj/kernel`, so its
    temporary files land there and not in the read-only tree, then
    `olddefconfig` and `check-kconfig.sh`. A FORCE grouped rule runs
    `$(KMAKE) bzImage`, which produces the kernel's `bzImage` and
    `usr/gen_init_cpio`. `KMAKE` fixes `KBUILD_BUILD_TIMESTAMP`, `_USER`,
    `_HOST` and `_VERSION`, since the kernel relinks on every run and its
    build counter and timestamp would otherwise change `bzImage`, and with it
    the disk image, every time (R20). `build/bzImage` depends on the kernel's file by
    timestamp and is written with `scripts/install-if-changed.sh`, so it
    only changes when its content does.
  - Init: each `.c` compiles once into `build/obj/init/`, and two static
    x86_64 programs link from those objects: `early-boot` and `init`.
    Every object also depends on `build/obj/init-flags`, a FORCE file holding
    the compile flags, since the `-D` constants aren't visible to `-MMD`.
  - Initramfs: an `INITRAMFS_LIST` built from `paths.mk` holds `/init` and
    the directories `/virtual`, its four mount points and `/volumes` (R15).
    It's written with `gen_init_cpio -t 0` (see the stamp rule below).
  - Edition image: a fresh stage under `build/obj/edition/`, made with
    `install -m`. Then `mkfs.erofs -zlz4hc --all-root`, with a fixed
    timestamp and UUID so the same inputs give the same image (R14).
  - Boot files: `cmdline`, `os-release` and `loader.conf` are written from
    make variables into `build/obj/boot/` with `install-if-changed`. The UKI
    comes from `ukify build --efi-arch=x64 --stub=… --linux --initrd --cmdline=@… --os-release=@…`
    (R16). It depends on the stub and on `ukify-args`, a FORCE file holding
    the arguments, so editing either rebuilds it.
  - Stamps (R38): `build/initramfs.cpio`, the UKI and the manifest are
    installed only when their content changed, so an unchanged one keeps an
    old time and would look out of date next to its inputs on every build.
    Each is built by the rule of a stamp under `build/obj/stamps/`, touched
    when the rule ran, and the file follows its stamp with an empty recipe,
    so the file's own time is its content's. A rule adds FORCE to the stamp
    while its file is missing, so a deleted file is built again.
  - Image-provided inputs: `/opt/systemd-boot-x64/*` carries the time of
    its image layer, which a branch switch can set back, so
    `build/obj/boot/boot-tools` (FORCE, installed only when changed) holds
    the hashes of the boot loader and the stub, the UKI stamp depends on it
    instead of on the stub's time, and the manifest stamp depends on it as
    well as on the files.
  - The disk: `build/obj/solibre-img.sha256` depends on every R20 input (not
    FORCE), through its stamp, and writes `sha256sum` of the
    R20 input files, `scripts/mkdisk.sh` and `EFI/Linux/dev.efi` among
    them, followed by a line holding the full `mkdisk.sh` argument list,
    through `install-if-changed`. The sizes, starts, filesystems and type
    GUIDs are constants in `mkdisk.sh`, so its hash covers them. Hashing
    `dev.efi` covers the stub and the `ukify` recipe, so the spike confirms
    `ukify` gives the same UKI from the same inputs.
    `build/solibre.img` depends on it, with the UKI and the edition image as
    order-only prerequisites, and runs `scripts/mkdisk.sh`.
- **`scripts/mkdisk.sh`** (POSIX sh):
  `mkdisk.sh <out> <boot-partname> <main-partname> <esp-file-map> <edition-image> <edition-dest> <dir>...`.
  It builds the FAT32 image with `mkfs.vfat`, `mmd` and `mcopy`, stages the
  main tree in a `mktemp -d` directory with mode 0755 directories and a 0644
  image, runs `truncate` and `mkfs.btrfs --rootdir`, lays out the GPT with
  `sfdisk`, writes both partitions in with `dd conv=notrunc`, and renames
  `<out>.tmp` to `<out>`. It contains no hierarchy path.
- **`scripts/install-if-changed.sh <src> <dst>`:** copies only when
  `cmp -s` finds a difference.

### Build environment: `Dockerfile`

- **Job:** R10 and Q2.
- **Interface:**
  - Pinned apt packages: `erofs-utils`, `btrfs-progs`, `dosfstools`,
    `mtools`, `fdisk` and `systemd-ukify`, plus its `python3-pefile`.
  - The amd64 `systemd-boot-efi` `.deb`, checksummed and extracted into
    `/opt/systemd-boot-x64`, giving `systemd-bootx64.efi` and
    `linuxx64.efi.stub`.
  - A venv, `/opt/solibre-python`, installed from a hash-pinned
    requirements list in `docker/requirements.txt`, which the install step
    bind-mounts with `RUN --mount=type=bind`, so no layer keeps it: the KDL
    library, pytest, ruff and mypy. The list is 32 KB,
    since every tool ships a wheel per platform, so it doesn't fit in the
    Dockerfile. `.dockerignore` lets that one file into the build context.
  - `kcov` v43 built from its checksummed release tarball; `clang-18`,
    `libclang-rt-18-dev`, and Mull 0.37.0's two checksummed `.deb`s, which
    provide `mull-runner` (test-scaffolding R21).

### Host runner: the Makefile's host section and `scripts/qemu.sh`

- **Job:** R11, R12 and R33 to R35, and the container runs.
- **Interface:**
  - `docker-image` runs `docker build --quiet` and is a prerequisite of
    every target that runs the container. `_vendor` mounts the vendor
    volumes read-write, and every other run mounts them `:ro`. No run uses
    `--privileged`, `--cap-add` or `--device`.
  - `scripts/qemu.sh firmware` prints the firmware code path, or the R35 error
    line followed by exit 1; it checks the variable template too.
  - `scripts/qemu.sh uefi|direct <disk> [--vars <file>] [--serial <file>] [--kernel <file> --initrd <file> --cmdline-file <file> [--append <words>]]`
    holds the shared machine settings and the virtio disk. The caller passes
    every artifact path. In `uefi` mode it
    adds the read-only code pflash and a vars pflash, which it copies from
    the firmware's `edk2-i386-vars.fd` template if the file is missing. In
    `direct` mode, which requires the three bracketed files, it adds
    `-kernel` and `-initrd` with the given files, and `-append` with the
    `--cmdline-file` line as read, then a space and `--append`'s words if
    given. Without `--serial` it opens a
    cocoa window at `QEMU_RES` with serial on stdio. With `--serial` it runs
    headless, with no monitor. It `exec`s QEMU, so the caller holds QEMU's
    PID. Any other mode, or `direct` without one of its three files, prints
    a usage line naming what's missing to stderr and exits 2.
  - `make run` uses `--vars build/edk2-vars.fd`. `make run-direct` passes
    `build/bzImage`, `build/initramfs.cpio` and `config/boot.cmdline`.

### Smoke test: `scripts/smoke-test.sh`

- **Job:** R36 and R37.
- **Interface:** reads its artifacts from `${BUILD_DIR:-build}` and
  `TIMEOUT`, and passes `qemu.sh` the same artifact paths it checked, with
  `config/boot.cmdline`. Each boot's checks are a data array of `label|needle`, as now.
  `boot <mode> <log> <stop-regex> [args]` starts `qemu.sh` in the
  background, polls the log every 0.2 s, kills QEMU at a stop line or when
  the time runs out, and records whether QEMU exited on its own. The
  scratch disk and vars live in one `mktemp -d` directory, removed by an
  `EXIT` trap.

### Gates and tests: `scripts/check`, `scripts/audit`, `tests/`, `pyproject.toml` and `.opengrep/solibre.yaml`

- **Job:** run the tests in [Testing](#testing) and enforce the
  [boundary rules](#boundary-rules).
- **Interface:** `tools/pathgen/tests/` holds pytest tests, and
  `src/commands/org.solibre.init/tests/` holds C unit tests with a minimal `check.h`
  harness, one binary per core module and one per program's steps, laid out as
  the sources are (`core/`, `sys/`, `steps/`), with the fake edges in
  `src/commands/org.solibre.init/tests/fakes/`. Shell tests are `tests/scripts/*.bats`,
  and build-output tests are `tests/build/*.bats`. The gate runs every
  `.bats` file except those under `tests/build/`.

### README

- **Job:** R4.

## Boundary types

- **KDL to the generator core:** `kdlnodes.parse` turns the library's document
  into `RawNode`s, plain Python values. The library's types stop there.
- **Generator to C and make:** `paths.h` macros, and `paths.mk` variables
  with the same names.
- **Makefile to C:** the four `-D` string macros. **Makefile to scripts:**
  arguments, with the hierarchy paths expanded from `paths.mk`.
- **Kernel to the init:** sysfs, procfs and efivarfs bytes. The edges read
  them into caller buffers, and the core parses them into `struct part`,
  `struct mount_entry` and UTF-8 strings.
- **Early-boot stage to edition init:** its argv, passed on unchanged. The
  edition init reads the edition id from the kernel command line again
  (R32), and doesn't trust the earlier stage.
- **Container to host:** files in `build/`: `bzImage`, `initramfs.cpio` and
  `solibre.img`. **Host to container:** the bind-mounted repository.
- **Paths in C:** every absolute path is a `paths.h` macro, an instance of a
  `_FMT` macro made with `snprintf`, or `path_join` of a base and a
  kernel-defined relative name, such as `class/block`. A path under staging
  is `path_cat(SOLIBRE_PATH_VOLUMES, <path after the switch>)`, so messages
  can show the after-switch path that R25 asks for.

## Flows

- **`make build`:** `docker-image`, `vendor` (read-write), then `_compile`
  (read-only vendor, R5): `paths.h` and `paths.mk` (R6, R7), `.config` and
  the check (R13), the kernel, `build/bzImage`, the init objects and both
  programs (R8), `initramfs.cpio` (R15), the edition stage and `dev.img`
  (R14), the boot files and UKI (R16), the manifest, then `mkdisk.sh` if the
  manifest changed (R17 to R20).
- **Boot:** OVMF, then systemd-boot, which `loader.conf` points at
  `dev.efi`, then the kernel with the UKI's command line and `/init`. Then
  the early-boot steps: mount the three kernel filesystems (R21); open the
  consoles; the edition id (R22) and its message; the loader entry (R23);
  partitions, retrying every 100 ms for 10 s (R24); mount the main
  partition at `/volumes`, then the edition image, then the boot partition
  (R25); the library folders (R26); runtime (R27); the message, moving the
  four `/virtual` mounts, deleting the initramfs, the switch and the exec
  (R28). Then the edition init: the consoles, the listings (R29), the mount
  table (R30), the write probe (R31), and the banner and finish (R32), then the console shells (console-shell R25).
- **`make run`:** build, then `qemu.sh uefi` (R33). **`make run-direct`:**
  build, then `qemu.sh direct` (R34).
- **Smoke test:** the artifact check (R37), then `qemu.sh firmware` (R35),
  the scratch copy, the UEFI boot, the direct boot with `--append poweroff`,
  and the checks and report (R36).

## State and concurrency

- **Init:** single-threaded. `struct pid1`, and the console fds in it,
  belong to `main` and are passed down. Nothing is global apart from
  `static const` tables. The early-boot stage owns every mount it makes
  until the switch hands them to the edition init. The early-boot stage neither
  forks nor handles signals; the edition init's supervisor is described in
  `docs/specs/console-shell/design.md`.
- **Build:** make runs with `-j` in the container. Each multi-output step is
  a grouped target. Outputs that dependents read are written to a temporary
  file and renamed, or written through `install-if-changed`. Two `make
  build`s at once over the same volumes aren't supported.
- **Data written at boot:** it lives in `build/solibre.img`, which only
  `mkdisk.sh` replaces, and only when the manifest changes (R20). The smoke
  test never touches it (R36).

## Errors

- **Generator:** the core raises `PathsError` and `kdlnodes.parse` raises
  `KdlInputError`. `__main__` catches `PathgenError` and `KdlInputError`,
  prints, exits 1 and leaves both outputs
  as they were. A failed recipe stops make with a non-zero status (R7).
- **Init:** the core and the edges return negative errnos, or result enums
  where outcomes differ, such as `PART_DUPLICATE`, and report nothing.
  Each step in a program turns a failure into its spec text with
  `strerror(-err)` and calls `pid1_fail`, which is the only place the boot
  failure happens. Before `console_open_active` succeeds, messages go to fd
  1 only.
- **Build scripts:** `set -eu`. A failing tool's own message is the error,
  and the script exits non-zero. `check-kconfig.sh` names the missing line.
- **Host scripts:** `qemu.sh firmware` prints the R35 line to stderr. The
  smoke test prints the FAIL lines, the serial log and `SMOKE TEST FAILED`,
  and exits 1 (R36), or prints the R37 line.

## Dependencies

- **A Python KDL v2 library:** `ckdl` (imported as `ckdl`), 1.0, called
  with `version=2`. `kdl-py`'s newest release, 1.2.0, parses KDL v1 only, so
  the fallback became the choice. Only `tools/kdlnodes/parse.py` imports it, so
  swapping is one file. The spike confirmed it parses KDL v2 and rejects invalid text
  with `ckdl.ParseError`.
- **pytest, ruff and mypy:** the generator's tests and the gate.
- **Container tools:** erofs-utils 1.7 (R14), btrfs-progs 6.6 (R18),
  dosfstools and mtools (R17), fdisk's `sfdisk` (R19), systemd-ukify 255
  (R16), and the amd64 `systemd-boot-efi` 255 (R10, R17).
- **Host:** Homebrew QEMU 11.1 and its edk2 firmware (R33).
- **Guides:** data/TOML for `pyproject.toml`, beyond the guides in the
  brief. `config/boot.cmdline`, like `*.kdl`, has no guide.

## Testing

- **Gate (`scripts/check`, budget about 15 s):**
  - ruff format and check, `mypy --strict` and pytest on the generator. The
    tests feed `RawNode`s to the core, one per row of the error table plus
    the valid cases. They test `__main__` on real files in
    `tmp_path`, checking for R7 that the outputs are untouched. A bats test
    also runs the paths rule through `make`, in a copy of the repository
    with a broken `paths.kdl`, and checks the status, the message and that
    both existing outputs are unchanged (R7). An R3
    acceptance test compares the real `paths.kdl`'s `paths.mk` values with
    the expanded tree, held as a literal list in the test. Another compiles
    the generated `paths.h` with the native `gcc -std=c17 -Wall -Wextra
    -Werror`. Another parses `manifest.kdl` and checks it holds no nodes
    (R1).
  - The C core unit tests, built with the container's native gcc and
    `-fsanitize=address,undefined`, so they also prove the core is
    portable C. They write under a temporary directory.
  - The step tests, built the same way: each program's `steps/` linked
    against fake `sys/` edges that return scripted errnos, and a fake
    `pid1_fail` that records the message and `longjmp`s back to the test.
    The fake `pid1_sleep_ms` returns at once. One case per boot-failure text in R21 to R32 asserts the exact message.
    Two cases per program run `boot_run` or `session_run` and compare the
    fakes' event log, so a swapped or missing step fails.
  - The gate runs pytest and both kinds of C test in the container through
    the Makefile's internal `_test` target, with its objects under a
    temporary directory. Unattended decision: there is no public
    `make test`. Not chosen: adding one to the spec's Make targets.
  - The existing C checks, now with the Makefile's flags (from a
    `_print-init-flags` target) and a `paths.h` generated into a temporary
    directory.
  - The architecture rules below, and the bats tests for `qemu.sh firmware`
    (R35, with a fake `brew` on `PATH`), the smoke test's artifact check
    (R37, through `BUILD_DIR`), and `qemu.sh uefi` and `direct` without
    `--serial` (R33, R34). Those use a fake `qemu-system-x86_64` that
    records its argv, and check the read-only code pflash, the vars under
    `build/`, the machine settings, virtio-gpu at `QEMU_RES`, cocoa,
    `-serial stdio` and the `-append` line.
- **Audit (`scripts/audit`):** `make build` (R5, R13). Then
  `tests/build/*.bats` in the container with the volumes mounted: R14
  through `fsck.erofs --extract` and `dump.erofs`, R15 through `cpio -tv`,
  R16 through `ukify inspect`, R17 through `mdir`, R18 by listing the btrfs
  image with `btrfs restore --dry-run` or `dump-tree` (the spike picks one),
  and R19 through `sfdisk --dump`. Then the R20 check: `touch` the inputs,
  run `make build` again, and compare the hash of `solibre.img`. Then the
  smoke test (R21 to R34, R36, Q1). Then an amd64 build of the image, with
  each R10 tool's version command run in both images (Q2). R11 is checked by
  hand in the spike, since editing the Dockerfile in a test costs a full
  rebuild. Then shell coverage under kcov, and Mull over each C test program,
  failing under 80% less listed equivalent mutants (test-scaffolding R14 to
  R20, R27 to R29).
- **To confirm in the spike:** the KDL library; the `LoaderEntrySelected`
  value for a type #2 entry (`dev.efi`); the erofs file-backed mount in
  7.3.3, adding `CONFIG_BLK_DEV_LOOP` only if needed; `gen_init_cpio -t`;
  `mkfs.erofs`'s fixed timestamp and UUID flags in 1.7; OVMF and the vars
  template; the mount sequence over `/volumes`; and the `.deb` version and
  URL.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Repository layout, Gates and tests |
| R2 | Repository layout, Gates and tests (architecture rule) |
| R3 | Paths source, Paths generator |
| R4 | README |
| R5 | Build, Host runner |
| R6 | Paths generator, Build |
| R7 | Paths generator, Build, Gates and tests (bats through `make`) |
| R8 | Init edges, Programs, Gates and tests (opengrep rule) |
| R9 | Build, Gates and tests (Makefile rule) |
| R10 | Build environment |
| R11 | Host runner |
| R12 | Host runner, Build (`mkdisk.sh`) |
| R13 | Kernel configuration, Build |
| R14 | Build |
| R15 | Build |
| R16 | Build, Build environment, Boot command line |
| R17 | Build (`mkdisk.sh`) |
| R18 | Build (`mkdisk.sh`) |
| R19 | Build (`mkdisk.sh`) |
| R20 | Build (manifest, `mkdisk.sh`, `install-if-changed.sh`) |
| R21 | Programs (early-boot steps), Init edges (`rootfs`), Gates and tests (step tests) |
| R22 | Init core (`cmdline`), Programs (`edition-id`), Gates and tests (step tests) |
| R23 | Init core (`efivar`), Init edges (`efi`), Programs, Gates and tests (step tests) |
| R24 | Init core (`partitions`), Init edges (`blockdev`), Programs, Gates and tests (step tests) |
| R25 | Init edges (`rootfs`, `files`), Programs, Gates and tests (step tests) |
| R26 | Init edges (`rootfs`), Programs, Gates and tests (step tests) |
| R27 | Init edges (`rootfs`), Programs, Gates and tests (step tests) |
| R28 | Init edges (`rootfs`), Programs, Gates and tests (step tests) |
| R29 | Init core (`listing`), Init edges (`files`), Programs (edition-init steps) |
| R30 | Init core (`mounttab`), Programs (edition-init steps) |
| R31 | Init edges (`files`), Programs (edition-init steps), Gates and tests (step tests) |
| R32 | Init core (`cmdline`), Init edges (`pid1`), Programs, Gates and tests (step tests) |
| R33 | Host runner (`qemu.sh`), Gates and tests (bats) |
| R34 | Host runner (`qemu.sh`), Boot command line, Gates and tests (bats) |
| R35 | Host runner (`qemu.sh firmware`), Smoke test |
| R36 | Smoke test |
| R37 | Smoke test |
| R38 | Build (stamps) |
| Q1 | Smoke test, Programs |
| Q2 | Build environment, Gates and tests (audit) |

## Boundary rules

Each rule is checked in `scripts/check` unless it says otherwise.

- The init core never includes anything but C standard headers and other
  core headers: no `<solibre/paths.h>`, POSIX, Linux or `sys/` header. A
  grep of `#include` lines in `core/` against an allowlist checks it, and so
  does building the core natively for the unit tests.
- The `steps/` objects call nothing but `steps/`, `sys/` and core functions
  and an allowlist of libc string and formatting functions. An `nm -u` of each
  object against the allowlist checks it, and so does linking the step
  tests against the fakes.
- No C string literal under `src/*/org.solibre.*/` begins with `/` (R8).
  This is the opengrep rule `solibre-no-absolute-path-literal`, matching
  `"=~/^\//"`.
- No file in `src/commands/org.solibre.init/` or `src/commands/org.solibre.init/tests/fakes/` but
  `sys/blockdev.c` contains `class/block`. `scripts/check-lines.sh
  class-block` checks it.
- No Makefile line matches R9's regex. `scripts/check-lines.sh r9` checks it, over
  the Makefile and `scripts/mkdisk.sh`.
- No Makefile recipe uses `--privileged`, `--cap-add`, `--device`, `mount`
  or `losetup` (R12). `scripts/check-lines.sh r12` checks it, the recipe's
  first word included.
- Every directory directly under `src/` is named by a bundle id (R2).
- `pathgen.tree` and `pathgen.render` never import `kdlnodes.parse`,
  `pathgen.__main__`, the KDL library, or `os`, `sys`, `io` or `pathlib`.
  Only `kdlnodes.parse` imports the KDL library. A pytest test checks
  every module's imports with `ast`.
- No build step writes under `vendor/*/*/src` (R5). The build enforces it,
  since every container run but `_vendor` mounts those volumes `:ro`.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-09 | Build | The disk manifest hashes `EFI/Linux/dev.efi` and writes the full `mkdisk.sh` argument list in place of the partition names. | architecture-reviewer 1 (design-2): a changed stub, `ukify` recipe or `mkdisk.sh` argument left a stale disk. |
| 2026-11-09 | Dependencies, Build environment | The KDL library is `ckdl` 1.0 with `version=2`, and the hash-pinned requirements live in `docker/requirements.txt`. | spike: `kdl-py` 1.2.0 is KDL v1 only, and the hash list is 32 KB. |
| 2026-11-09 | Programs, Init edges, Testing, Boundary rules, Traceability | `main` is split from the steps in `steps/`. The steps call Linux only through `sys/`, which gains `files_exists`, `files_probe_create`, `pid1_exec` and `pid1_uname`. Step tests link them against fake edges, and an `nm -u` rule keeps them that way. | spec-reviewer 7 and architecture-reviewer 5 (spike-1): the boot-failure branches had no evidence, and the programs made raw system calls. |
| 2026-11-09 | Build environment | `docker/requirements.txt` is bind-mounted into its install step. | resource-leak-reviewer 5 (spike-1): copying it in left it in a layer. |
| 2026-11-09 | Programs, Testing | The step headers declare each step (`boot_*`, `session_*`) and a `*_run`, instead of exporting a table, so the step tests call one step at a time. The `nm -u` rule also accepts the steps' own functions. | spiker (fix round): the table was `static`, so a test could not reach one step. |
| 2026-11-09 | Programs, Boundary rules | `main` calls `boot_run` or `session_run`, `struct session` and the `session_<name>` steps are named, and the `nm -u` rule lists `steps/` functions as allowed. | architecture-reviewer 1 (design-4): the rule and the edition init's interface were only in the change log. |
| 2026-11-09 | Paths generator | `PathEntry` carries `c_format`, so `render` doesn't parse placeholders. | architecture-reviewer 7 (spike-1): the placeholder syntax lived in two modules. |
| 2026-11-09 | Build | `KMAKE` fixes the kernel's build counter, timestamp, user and host, and the internal section is skipped by the host's Make 3.81. | spike: without it every `make build` produced a new `bzImage` and disk (R20), and Make 3.81 warns on grouped targets. |
| 2026-11-09 | Build | `paths.h` and `paths.mk` are `.PRECIOUS`. | spec-reviewer 1 (spike-1): `.DELETE_ON_ERROR` deleted `paths.h` when the generator failed (R7). |
| 2026-11-09 | Testing, Traceability | A bats test checks R7 through `make`. The gate runs pytest and the C tests through `_test`, and there's no public `make test`. | spec-reviewer 1 and 4 (spike-1): R7 was only tested through `python -m pathgen`, and the spike added an undescribed `make test`. |
| 2026-11-09 | Programs | `steps/edition-id` reads the edition id for both programs. | architecture-reviewer 2 (spike-1): the R22 step was written twice and had drifted. |
| 2026-11-09 | Programs | The kernel filesystems, runtime tmpfs, boot partition and edition image get `nosuid`, `nodev`, `noexec` and mask options. | security-reviewer 2 (spike-1): the mounts had no least-privilege flags. |
| 2026-11-09 | Init edges | `efi_loader_entry` returns `EFI_UNMOUNT_FAILED`, a boot failure (R23). | resource-leak-reviewer 2 (spike-1): a failed unmount was ignored. |
| 2026-11-09 | Init edges | `efi_vars_dir` gives the steps the efivarfs mount point, so only `efi.c` builds it. | architecture-reviewer 1 (spike-2): the steps and `efi.c` each built the path. |
| 2026-11-09 | Programs | The mount flags list efivarfs, read-only and `nosuid,nodev,noexec`. | spec-reviewer 9 (spike-2): the spike's efivarfs flags weren't in the design. |
| 2026-11-09 | Init edges | `blockdev_scan` returns `-E2BIG` when partitions are left over. | bug-reviewer 5 (spike-1): a full buffer hid partitions and duplicates. |
| 2026-11-09 | Init edges, Testing | `sys/` gains `pid1_sleep_ms`, the wait between R24's scans, and the step tests' fake returns at once. | architecture-reviewer 1 (design-3): the retry needed a sleep the `nm -u` rule forbids in `steps/`, and the not-found test would have waited 10 s. |
| 2026-11-09 | Init edges, Testing | `rootfs_delete_below` holds the folder walk, and `rootfs_delete_initramfs` calls it on the root. | builder (rebuild): the walk could not be tested natively on `/`, and its depth limit and failure paths needed a test. |
| 2026-11-09 | Host runner, Smoke test | `qemu.sh firmware` also checks the variable template, so the smoke test stops with the R35 line when it is missing. | spec-reviewer 1 (rebuild-3): the smoke test never showed the template error. |
| 2026-11-09 | Host runner | `qemu.sh` exits 2 with a usage line for an unknown mode or a missing `direct` file. | architecture-reviewer 8 (spike-1): those cases gave confusing QEMU errors. |
| 2026-11-09 | Testing, Gates and tests, Traceability | Bats tests check the argv of `qemu.sh uefi` and `direct` with a fake QEMU. | spec-reviewer 6 (spike-1): the R33 and R34 window paths had no test. |
| 2026-11-09 | Boot command line | The UKI's `cmdline` file has no newline. | spec-reviewer 12 (spike-1): the UKI's `.cmdline` wasn't the boot command line (R16). |
| 2026-11-09 | Build | The UKI depends on the stub and on a `ukify-args` file, and every init object on an `init-flags` file. | architecture-reviewer 1 and bug-reviewer 1 (rebuild-1): a new stub, edited `ukify` arguments or an edited build-wide constant left a stale output. |
| 2026-11-09 | Init edges, Boundary rules | `blockdev_scan` names the block devices folder in `failed`, as `rootfs_delete_initramfs` does, and `blockdev_scan_dir` scans any folder for a native test. `scan_partitions` prints that path, and `blockdev.h` no longer exports `BLOCKDEV_NAME`. | architecture-reviewer 2 and cleanliness-reviewer 4 (rebuild-1), option 2: the step rebuilt the edge's path. |
| 2026-11-09 | Boundary rules, Testing, Build environment | The line rules run through `scripts/check-lines.sh`; the step tests check run order; the audit adds kcov and Mull. | test-scaffolding: deferred test-reviewer findings 8, 10, 11 and 12 (rebuild-1). |
| 2026-11-10 | Build | The initramfs, UKI and manifest are built through stamps, so a build with no change runs none of their steps (R38). | User request: cache the build. |
| 2026-11-10 | Build | The init object rule adds `-MP` to `-MMD`, so a header removed by a branch switch no longer fails the build from a stale `.d` file. | switching between the spike and rebuild branches broke the shared object cache |
| 2026-11-10 | Init edges, Flows, State and concurrency | `pid1_finish` idles in `pid1_idle`; the banner and finish are followed by the console shells; the early-boot stage alone neither forks nor handles signals. | console-shell R38. |
| 2026-11-11 | Paths generator | `pathgen` runs as `python -m tools.pathgen` from the repository root. | process-identities: every tool under `tools/` is imported as `tools.<pkg>`, so mutmut's mutant names match the modules the tests import. |
| 2026-11-11 | Paths generator, Boundary types, Errors, Dependencies, Testing, Boundary rules | The KDL edge (`kdl_input.py`) and `RawNode` move to the shared `tools/kdlnodes/`; `__main__` catches `KdlInputError` beside `PathgenError`, with the same message and status. | process-identities: `identgen` needs the same edge, and a copy fails the audit's `jscpd`. |
| 2026-12-13 | R11, Repository layout: `src/` and `src/commands/org.solibre.init/manifest.kdl`, Init core: `src/commands/org.solibre.init/core/`, Init edges: `src/commands/org.solibre.init/sys/`, Gates and tests: `scripts/check`, `scripts/audit`, `tests/`, `pyproject.toml` and `.opengrep/solibre.yaml`, Boundary rules | Paths moved by source-layout. | source-layout R14. |
