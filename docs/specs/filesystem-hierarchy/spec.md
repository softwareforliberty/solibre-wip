# Spec: Solibre filesystem hierarchy and first boot into it

## Summary

Solibre is an operating system on the Linux kernel. It is not a Linux
distribution and keeps no Unix directory layout. This spec does two things.
It sets the Solibre filesystem hierarchy as the standard every later
component follows ([The hierarchy standard](#the-hierarchy-standard)). It
also specifies the first milestone, which boots Solibre into that hierarchy
in QEMU. `config/paths.kdl` declares every path once. The build turns it
into a C header and a make fragment, and builds a read-only erofs edition
image and an initramfs early-boot stage. It assembles them into a GPT disk
image that systemd-boot boots under UEFI firmware. The developer uses it
through `make build`, `make run`, `make run-direct` and `make smoke-test`.
Every later Solibre component uses the hierarchy.

## Scope

**In scope:**

- The hierarchy standard: the tree, the naming rules, the data-lifetime
  table, the scopes, the zero-legacy-directories rule and the vendor
  ground rule.
- `config/paths.kdl`, and the header and make fragment generated from it.
- The Dockerfile tools, and the additions to the kernel config fragment.
- The edition image, the initramfs, the UKI, the EFI and main partitions,
  and `build/solibre.img`.
- The early-boot stage and the edition init, both in
  `src/commands/org.solibre.init/`.
- `make run` booting under OVMF, `make run-direct`, and the smoke test.
- Moving `src/init/` to `src/commands/org.solibre.init/`, and updating the README.
- This spec is the human-readable form of the standard. It lives in
  `docs/specs/filesystem-hierarchy/`, replacing the planned
  `docs/specs/filesystem-hierarchy.md`, which isn't created.

**Out of scope** (later milestones; [The hierarchy standard](#the-hierarchy-standard)
holds whatever rules are already decided for them):

- musl and the system-layer overrides of the libc functions that hardcode
  Unix paths.
- Accounts, the secrets store, and user and group lookups.
- The manifest format, applications and installing `.app` bundles.
- Component indexes, lookup across scopes, and resolving name clashes.
- Per-user runtime folders, since no users exist yet.
- Boot counting and automatic fallback, and testing them.
- Live USB, Secure Boot and localised display names.
- Verifying the edition image before it's mounted, such as with dm-verity
  or fs-verity, which comes with Secure Boot. Until then, anyone who can
  write the main partition can replace the edition.
- The module loader, and pointing the kernel's helper and firmware paths
  into the tree.
- Any release scheme for edition ids.

## Definitions

- **Solibre:** the OS. It is written "Solibre" in prose, and `solibre` in
  paths and ids.
- **Hierarchy path:** a path declared in `config/paths.kdl`. The full set
  is [The tree](#the-tree).
- **Placeholder:** the part of a path segment written `{<name>}`, with no
  comma, which stands for a value chosen at run time. In
  [The tree](#the-tree), `{a,b,…}` with commas isn't a placeholder: it
  lists alternative segments, each giving a separate path. The full set of
  placeholders is:
  - `{app-name}`: an app's name;
  - `{bundle}`: a bundle id;
  - `{abi-major}`: a library's ABI major version, a decimal number;
  - `{host-bundle}`: the bundle id of a plug-in's host;
  - `{edition-id}`: an edition id;
  - `{user}`: an account name;
  - `{volume}`: a volume name.
- **Bundle:** a self-contained folder holding one piece of software. Its
  **bundle id** is reverse-domain: two or more labels joined by `.`. Each
  label matches `[a-z0-9]+(-[a-z0-9]+)*`, for example `org.solibre.init`.
- **Edition:** a read-only erofs image of system software. Its **edition
  id** matches `[a-z0-9]+(-[a-z0-9]+)*` and is at most 64 characters long.
  Local builds use `dev`.
- **Naming rule:** a fixed path segment, with any placeholders replaced by
  `x`, matches `[a-z0-9]+(-[a-z0-9]+)*(\.[a-z0-9]+)?`.
- **Legacy directory:** any of `etc bin usr lib lib64 sbin dev proc sys tmp
  var run home root mnt media opt srv boot`, as an entry of `/`.
- **Main partition:** the btrfs partition whose GPT partition name is
  `solibre-main`.
- **Boot partition:** the FAT32 EFI system partition whose GPT partition
  name is `solibre-boot`.
- **Early-boot stage:** `/init` in the initramfs.
- **Edition init:** `/system/current/commands/org.solibre.init/init`,
  which runs as PID 1 after the switch to the main partition. Both it and
  the early-boot stage are built from `src/commands/org.solibre.init/`.
- **Init message:** a line `init: <text>`. Init writes it to every console
  listed in `/virtual/kernel/class/tty/console/active`, so it appears on the
  serial port and in the window. Before `/virtual/kernel` and
  `/virtual/devices` are mounted, init writes it only to the console the
  kernel opened for it. It does the same when the active consoles file
  can't be read or none of its consoles opens, since a failure message
  needs a console.
- **Boot failure:** init prints the init message `init: error: <message>`.
  If the kernel command line has the bare word `poweroff`, init then syncs
  and powers the machine off. Otherwise it idles forever. As PID 1, it never
  exits.
- **Listing line:** the init message `init: <dir> contains: <names>`.
  `<names>` is every entry of `<dir>` except `.` and `..`, sorted by byte
  value and separated by single spaces.
- **Boot command line:** `console=ttyS0 console=tty0 fbcon=font:TER16x32
  solibre.edition=dev`.
- **The container:** a run of the `myfoss-os-dev$S` image as the Makefile
  starts it.

## Requirements

### Repository layout

- **R1:** `src/init/` no longer exists. `src/commands/org.solibre.init/` holds the
  init's C sources and `manifest.kdl`. That file is a valid KDL v2 document
  whose only content is a comment saying the manifest format is designed
  later.
- **R2:** Every directory directly under `src/` is named by a bundle id.
  Now: source-layout R15.
- **R3:** `config/paths.kdl` declares each path in
  [The tree](#the-tree) exactly once, and no other path. Acceptance: the
  values in the generated `paths.mk` are exactly the tree's paths, with
  each `{a,b,…}` list expanded and trailing `/` removed, and every id
  follows the id convention in [Paths files](#paths-files).
- **R4:** The README calls the OS Solibre. Its targets table lists every
  target in [Make targets](#make-targets), and its layout section
  describes `src/<kind>/<bundle-id>/`, `config/paths.kdl` and
  `docs/specs/filesystem-hierarchy/`.

### Vendor sources

- **R5:** No build step writes under `vendor/*/*/src/`: only each package's
  `get.sh` does. The kernel is built out of tree in `build/obj/kernel`. Its
  config is `x86_64_defconfig` and `kvm_guest.config`, merged with
  `config/kernel.config` by `scripts/kconfig/merge_config.sh`, and no patch
  is applied. Acceptance: `make build` succeeds with every vendor `src/`
  volume mounted read-only during compilation.

### Paths generation

- **R6:** In the container, the build generates
  `build/obj/include/solibre/paths.h` and `build/obj/paths.mk` from
  `config/paths.kdl`, as described in
  [Paths files](#paths-files). After `paths.kdl` is edited, the next
  `make build` regenerates both and rebuilds everything that uses them.
- **R7:** When `paths.kdl` breaks a rule in [Paths files](#paths-files),
  the generator prints the matching message from the error table to
  stderr, exits with status 1 and doesn't update either output.
  `make build` then stops with a non-zero status.
- **R8:** No C source or header under `src/*/org.solibre.*/` contains a
  string literal that begins with `/`. Every hierarchy path the code uses
  comes from `paths.h`.
- **R9:** The Makefile takes every hierarchy path it uses from `paths.mk`.
  Acceptance: no line of the Makefile matches the extended regex below.
  Its first and last `/` are part of the pattern, not delimiters:
  `/(applications|components|library|system|users|virtual|volumes)([^a-z0-9.-]|$)|(^|[^a-z0-9.-])(applications|components|library|system|users|virtual|volumes)/`.

### Build environment

- **R10:** The container provides:
  - `mkfs.erofs`, `fsck.erofs`, `mkfs.btrfs`, `btrfs`, `mkfs.vfat`,
    `mcopy`, `mdir`, `sfdisk` and `ukify`;
  - the x86_64 systemd-boot binary and the x86_64 UKI stub, on arm64 and
    amd64 hosts alike;
  - a pinned version of a Python library that parses KDL v2.
- **R11:** Every make target that runs the container first rebuilds
  `myfoss-os-dev$S` if the Dockerfile has changed since the existing image
  was built.
- **R12:** The container runs without `--privileged`, added capabilities
  or devices. The build creates no loop device and mounts nothing.

### Kernel configuration

- **R13:** `config/kernel.config` keeps its current settings and adds the
  options below. After the merge, `build/obj/kernel/.config` has each one
  as listed:
  - `CONFIG_EROFS_FS=y`, `CONFIG_EROFS_FS_ZIP=y` (LZ4),
    `CONFIG_EROFS_FS_ZIP_ZSTD=y` and `CONFIG_EROFS_FS_BACKED_BY_FILE=y`;
  - `CONFIG_BTRFS_FS=y`, `CONFIG_VFAT_FS=y`, `CONFIG_EFI_STUB=y`,
    `CONFIG_EFIVAR_FS=y`, `CONFIG_DEVTMPFS=y` and
    `# CONFIG_DEVTMPFS_MOUNT is not set`.

  Add `CONFIG_BLK_DEV_LOOP=y` only if the edition image can't be mounted
  from its file without it.

### Build outputs

- **R14:** `build/obj/editions/dev.img` is an LZ4HC-compressed erofs
  image, owned by uid and gid 0. Its entries are those of console-shell
  R17 (`docs/specs/console-shell/spec.md`); its other properties are
  these: `commands/org.solibre.init/init` is a static x86_64 ELF
  executable with mode 0755, and `commands/org.solibre.init/manifest.kdl`
  is identical to the source, with mode 0644.
- **R15:** `build/initramfs.cpio` is a newc archive owned by uid 0. It
  holds `/init`, the early-boot stage, as a static x86_64 ELF with mode
  0755. Its only other entries are directories that are hierarchy paths.
  It has no device node, and no legacy directory.
- **R16:** The UKI `EFI/Linux/dev.efi` is built by `ukify` with the x86_64
  stub. It holds:
  - `build/bzImage` and `build/initramfs.cpio`;
  - the boot command line;
  - an os-release with exactly `NAME="Solibre"`, `ID=solibre` and
    `PRETTY_NAME="Solibre dev"`.
- **R17:** The boot partition holds exactly:
  - `EFI/BOOT/BOOTX64.EFI`, the x86_64 systemd-boot;
  - `EFI/Linux/dev.efi`;
  - `loader/loader.conf`, with the two lines `default dev.efi` and
    `timeout 0`.
- **R18:** The main partition holds exactly the directories `applications
  components library library/settings library/settings/machine
  library/settings/machine/org.solibre.display system system/boot
  system/current system/editions users virtual virtual/devices
  virtual/processes virtual/kernel virtual/runtime volumes`, with mode
  0755. It also holds the file `system/editions/dev.img`, a byte-for-byte
  copy of `build/obj/editions/dev.img` with mode 0644, and the file
  `library/settings/machine/org.solibre.display/display.kdl`, a
  byte-for-byte copy of `src/services/org.solibre.display/display.kdl` with mode
  0644, and the file `library/settings/machine/org.solibre.display/startup.kdl`,
  a byte-for-byte copy of `src/services/org.solibre.display/startup.kdl` with mode
  0644. Everything is owned by uid and gid 0.
- **R19:** `build/solibre.img` is a GPT disk image laid out as in
  [Disk image](#disk-image).
- **R20:** The inputs of `build/solibre.img` are `build/bzImage`,
  `build/initramfs.cpio`, `build/obj/editions/dev.img`, the systemd-boot
  binary, the x86_64 UKI stub, `loader.conf`, the os-release, the boot
  command line, `config/paths.kdl`, `src/services/org.solibre.display/display.kdl`,
  `src/services/org.solibre.display/startup.kdl`, the layout in
  [Disk image](#disk-image), and the commands that build the UKI and
  assemble `build/solibre.img`, wherever the build keeps them. If none of
  them has changed in content since
  `build/solibre.img` was built, `make build` leaves it byte-for-byte
  unchanged, even when their timestamps have changed, so data written by
  earlier boots survives. If any has changed in content, `make build`
  replaces it with a fresh image.

- **R38:** `make build` on a tree where nothing has changed in content runs
  no step that builds an artifact: no compile, no link, no `gen_init_cpio`,
  `mkfs.erofs`, `ukify`, `sha256sum` or `mkdisk.sh`. It runs only the
  kernel's own up-to-date check and the comparison of the small generated
  files with what is already there, and the hash of the systemd-boot
  binary and the UKI stub, which come from the build image and whose
  timestamps can't be trusted (R20). Touching an input without changing its
  content may run the step that reads it, but never a step after it that
  would produce the same output (R20). Acceptance:
  `tests/scripts/make_noop_build.bats`.
  Now: mutation-scope R36.

### Early boot

- **R21:** The early-boot stage mounts devtmpfs at `/virtual/devices`,
  proc at `/virtual/processes` and sysfs at `/virtual/kernel`. Then it
  prints `init: early boot for edition <edition-id>`.
- **R22:** The edition id is the value of the last `solibre.edition=` on
  the kernel command line. If it's absent, that's the boot failure
  `no solibre.edition= on the kernel command line`. If it breaks the
  edition id rule, that's the boot failure `invalid edition id '<value>'`;
  a value longer than 79 characters is shown cut to its first 79.
- **R23:** The stage prints `init: boot loader entry: <value>`. The value
  is read from the EFI variable
  `LoaderEntrySelected-4a67b082-0a4c-41cf-b6c7-440b29bb8c4f`, through
  efivarfs mounted read-only at `/virtual/kernel/firmware/efi/efivars` and
  unmounted again before the switch. The machine booted through UEFI when
  `/virtual/kernel/firmware/efi` exists. The value is `none` when it
  didn't, or when the variable is missing, can't be read or isn't valid
  UTF-16. If the machine booted through UEFI but efivarfs can't be
  mounted, that's the R25 boot failure `cannot mount efivarfs at
  /virtual/kernel/firmware/efi/efivars: <strerror>`. If it can't be
  unmounted, that's the boot failure `cannot unmount
  /virtual/kernel/firmware/efi/efivars: <strerror>`. A loader entry longer
  than 127 bytes is reported as `none`.
- **R24:** The stage looks for the main and boot partitions by GPT
  partition name, and retries for up to 10 seconds until the main
  partition appears. Then it prints `init: main partition: <device>`,
  using the kernel's device name, such as `vda2`. The boot failures are:
  - `partition <name> not found`, when either partition is missing;
  - `more than one <name> partition: <devices>`, when a name matches
    more than one partition. `<devices>` is the kernel names of those
    partitions in scan order, separated by `, `.

  A block device whose `uevent` file can't be read, or whose path doesn't
  fit, is skipped, not a boot failure: it can vanish while the stage
  retries, and a wanted partition that is skipped ends as `partition
  <name> not found`.
- **R25:** The stage mounts:
  - the main partition, as btrfs, read-write;
  - `/system/editions/<edition-id>.img`, as erofs, read-only, at
    `/system/current`, then printing
    `init: mounted edition <edition-id> (erofs, read-only) at /system/current`;
  - the boot partition, as vfat, read-only, at `/system/boot`.

  A missing image is the boot failure
  `edition image /system/editions/<edition-id>.img not found`, and one that
  can't be read is R32's `cannot read <path>: <strerror>`. A mount
  that fails is the boot failure `cannot mount <what> at <path>: <strerror>`,
  where `<what>` is the device name or the image path. The R21, R23 and
  R27 mounts fail the same way, with the filesystem type as `<what>`.
  Paths in messages are written as they appear after the switch, except
  the initramfs paths in R28. The main partition's `<path>` is therefore
  `/`, as in `cannot mount vda2 at /: <strerror>`.
- **R26:** The stage creates whichever of these folders on the main
  partition are missing, with mode 0755, and leaves the existing ones and
  their contents unchanged:
  - `/library/settings/machine`;
  - `/library/settings/editions/<edition-id>`;
  - `/library/state/editions/<edition-id>`;
  - `/library/caches/editions/<edition-id>`;
  - `/library/logs`.

  A failure is the boot failure `cannot create <path>: <strerror>`. The
  edition init then gives the two settings roots to `config`
  (config-service R54).
- **R27:** The stage mounts a tmpfs, mode 0755, at `/virtual/runtime`, and
  creates `machine` and `users` in it. A failure to create either is
  R26's boot failure `cannot create <path>: <strerror>`.
- **R28:** The stage prints `init: switching to the main partition` and
  moves the `/virtual` mounts into the main partition. It deletes the
  initramfs files, makes the main partition `/`, and execs the edition
  init as PID 1, passing on its own arguments. A step that fails is the
  boot failure:
  - `cannot move <path>: <strerror>`, for a `/virtual` mount;
  - `cannot delete <path>: <strerror>`, with the file's initramfs path;
  - `cannot switch to the main partition: <strerror>`;
  - `cannot run <path>: <strerror>`, for the exec.

### Edition init

- **R29:** The edition init prints listing lines for `/`, `/library` and
  `/virtual/runtime`, in that order.
- **R30:** It prints `init: mount <mount point> <fstype> <ro|rw>` for each
  entry of `/virtual/processes/self/mounts`, in table order. The table
  holds exactly `/` (btrfs, rw), `/virtual/devices` (devtmpfs),
  `/virtual/processes` (proc), `/virtual/kernel` (sysfs),
  `/virtual/runtime` (tmpfs), `/system/current` (erofs, ro) and
  `/system/boot` (vfat, ro).
- **R31:** It tries to create a file in `/system/current`. If that fails
  with EROFS, it prints
  `init: write to /system/current refused: Read-only file system`. If
  creating the file succeeds, it removes it, and that's the boot failure
  `/system/current is writable`. Any other error is the boot failure
  `write to /system/current failed: <strerror>`.
- **R32:** It prints `init: booted Solibre <edition-id> on Linux <release>
  <machine>`, taking the edition id as R22 describes. If its arguments
  include `poweroff`, it then prints `init: powering off`, syncs and powers
  off. Otherwise it starts the console shells (console-shell R25). In
  either stage, a directory, file or
  mount table init can't read is the boot failure
  `cannot read <path>: <strerror>`, unless another requirement gives that
  read a different outcome, as R23 does for the EFI variable, the Init
  message definition does for the active consoles file and R24 does for a
  block device's `uevent` file. A kernel
  release it can't get is `cannot read the kernel version: <strerror>`. A
  path longer than init supports is the boot failure
  `path too long: <name>`, where `<name>` is the entry or segment being
  appended to a base path.

### Running and testing

- **R33:** `make run` builds, then boots `build/solibre.img`, writable, on
  the host. It uses the UEFI firmware
  `$(brew --prefix qemu)/share/qemu/edk2-x86_64-code.fd` read-only, and
  never modifies it. Any writable firmware variable store lives under
  `build/`. It keeps the current machine settings: `q35`, `-cpu max`, 2
  CPUs, 2 GiB, `-no-reboot`, virtio-gpu at `QEMU_RES` (default
  `2560x1600`), a cocoa window, and the serial port on the terminal.
- **R34:** `make run-direct` builds, then boots `build/bzImage` and
  `build/initramfs.cpio` directly, without firmware or systemd-boot, with
  the boot command line. It uses the same disk, machine, display and
  serial port as `make run`.
- **R35:** If the firmware file or the firmware's variable template
  `edk2-i386-vars.fd` is missing, or `brew --prefix qemu` fails,
  `make run` and the smoke test print a line that begins
  `error: UEFI firmware not found` and names what they looked for. They
  then exit non-zero without starting QEMU.
- **R36:** The smoke test runs each of the boots in
  [Smoke test](#smoke-test) on its own fresh scratch copy of
  `build/solibre.img`.
  It never modifies `build/solibre.img` or the firmware. It prints each
  check as `  PASS  <label>` or `  FAIL  <label>  (expected: <text>)`.
  If a check fails, it prints the serial output and `SMOKE TEST FAILED`
  and exits 1. If every check passes, it prints `all checks passed` and
  exits 0.
- **R37:** If `build/solibre.img`, `build/bzImage` or
  `build/initramfs.cpio` is missing, the smoke test prints
  `<file> missing; run 'make build' first` and exits 1.

## Interfaces

### The hierarchy standard

This section is normative for every Solibre component. The milestone builds
only what the requirements above say.

- **Layers:** from the bottom up, the layers are:
  - the Linux kernel, `vendor/kernel/org.kernel.linux/src`, unmodified;
  - kernel shims in `src/`, only when needed;
  - libc (musl);
  - the Solibre system layer, `src/*/org.solibre.*`;
  - apps and components.
- **Vendor ground rule:** no `vendor/*/*/src` is ever edited. A dependency
  is adapted only through its build configuration and through shims or
  overrides in our `src/`. Upgrading one means changing its `get.sh`. The
  kernel is adapted only through `config/kernel.config`, the kernel
  command line, runtime settings and shims in our sources.
- **Zero legacy directories:** `/` holds exactly `applications components
  library system users virtual volumes`. Kernel filesystems are mounted
  under `/virtual`. The only exception is the initramfs root, including
  the kernel's built-in default initramfs content, until it is deleted at
  the switch.
- **Kinds and scopes:** non-app software is grouped by kind: `commands`,
  `libraries`, `services`, `fonts`, `plugins` and `drivers`. Each bundle
  is self-contained and has a `manifest.kdl`. There are three scopes, each
  with the components shape:
  - edition: `/system/current`, read-only, with `drivers/{bundle}/` in
    place of `drivers/{edition-id}/{bundle}/`, since an edition's drivers
    are built for its own kernel;
  - machine: `/applications` and `/components`;
  - user: `/users/{user}/applications` and `/users/{user}/components`.

  Lookup goes user, then machine, then edition, and name clashes are
  resolved at install time from manifests. A delivered package may hold
  several bundles, and uninstalling it removes them all.
- **Apps:** apps are `<app-name>.app` bundles. Putting one in an
  `applications` folder installs it, and there are no shortcuts. The
  edition's built-in apps, in `/system/current/applications`, are shown
  together with `/applications`. An app's manifest can declare commands, services and plug-ins, which are used
  from inside the `.app` without copying.
- **Rules for later parts:** the milestone builds only what its
  requirements name, such as the btrfs main partition and the `dev` UKI.
  - **Accounts:** machine-level data shared by every edition, in
    `/library/settings/machine/org.solibre.accounts/`. The system layer
    provides user and group lookups (`getpwnam` and the rest), overriding
    musl's, and reads that store directly. There is no NSS and no `/etc`.
    Secrets are kept in a separate store that only the login service can
    read.
  - **libc:** musl is configured with Solibre's paths, and its dynamic
    loader lives in `/system/current/libraries/org.libc.musl/{abi-major}/`.
    The system layer overrides the functions that hardcode Unix paths:
    user and group lookups, the DNS resolver, `system()` and `popen()`,
    and the temp-file functions.
  - **Kernel paths:** the init, the `modprobe` and `poweroff` helpers and
    the firmware path point into the tree, set through the kernel command
    line (`init=`, `firmware_class.path=`) and runtime settings. Solibre's
    own module loader replaces modprobe.
  - **Boot:** `/system/boot` holds systemd-boot and one UKI per edition,
    with boot counting and automatic fallback.
  - **Migration:** the main partition is btrfs, and per-edition data is
    migrated instantly with copy-on-write copies.
  - **Live USB:** it uses the same layout and edition image, with a
    writable overlay in RAM or on a persistence partition.
  - **Runtime:** `/virtual/runtime/users/{user}/` is private to that user:
    no other user can read or write it.
- **Formats:** files people write, such as manifests and `paths.kdl`, are
  KDL v2. The config server stores program-written settings at
  `<scope root>/{bundle}/<schema-version>/<config-name>.kdl`, in a
  format it owns.
- **Names:**
  - The fixed segments of hierarchy paths follow the naming rule.
    Placeholder values follow their own rules: `{bundle}` and
    `{host-bundle}` the bundle id rule, `{edition-id}` the edition id
    rule, and `{abi-major}` is a decimal number. App, user and volume
    names can be any file name. Names that firmware or a vendor mandates,
    under `/system/boot` and inside bundles, are exempt.
  - On-disk names never change: the file manager shows localised display
    names.
  - Bundle ids are reverse-domain.

  Now: file-libraries R29: the kinds gain `icons`, and the components shape
  gains `icons/{bundle}/`, so an icon theme is found at
  `/system/current/icons/{bundle}/`, `/components/icons/{bundle}/` and
  `/users/{user}/components/icons/{bundle}/`, looked up user, then machine,
  then edition.

#### The tree

Every prefix of a listed path is a hierarchy path too, and so is `/`. The
**components shape** is:

```
commands/{bundle}/   libraries/{bundle}/{abi-major}/   services/{bundle}/
fonts/{bundle}/      plugins/{host-bundle}/{bundle}/   drivers/{edition-id}/{bundle}/
icons/{bundle}/
```

Now: file-libraries R29: the components shape gains `icons/{bundle}/`, and the
tree the six paths it adds under `/components`, `/system/current` and
`/users/{user}/components`.

```
/applications/{app-name}.app/          machine apps
/components/                           components shape (machine)
/library/settings/machine/{bundle}/    edition-independent settings
/library/settings/editions/{edition-id}/{bundle}/
/library/state/editions/{edition-id}/{bundle}/
/library/caches/editions/{edition-id}/{bundle}/
/library/logs/{bundle}/
/system/boot/                          boot partition
/system/editions/{edition-id}.img      edition image (a file)
/system/current/                       booted edition, read-only; components shape,
                                       with drivers/{bundle}/
/system/current/applications/{app-name}.app/  built-in apps, shown with /applications
/users/{user}/{desktop,documents,downloads,music,pictures,videos}/
/users/{user}/applications/{app-name}.app/
/users/{user}/components/              components shape
/users/{user}/library/{settings,state,caches}/editions/{edition-id}/{bundle}/
/users/{user}/library/logs/{bundle}/
/users/{user}/library/trash/           the Trash folder (files-app)
/virtual/devices/  /virtual/processes/  /virtual/kernel/   devtmpfs, proc, sysfs
/virtual/runtime/machine/{bundle}/     tmpfs
/virtual/runtime/machine/{bundle}/socket   each service's own socket: the config and pinned-places services'
/virtual/runtime/users/{user}/{bundle}/
/virtual/runtime/users/{user}/temp/
/volumes/{volume}/                     mounted disks and removable media
```

| Data kind | Per edition | Survives reboot | Deletable |
| --- | --- | --- | --- |
| settings | yes, except `settings/machine` | yes | no |
| state | yes | yes | no |
| caches | yes | yes | any time |
| logs | no | yes | rotated |
| trash | no | yes | by the user |
| runtime, temp | no | no (RAM) | cleared at boot |

Now: pinned-folders R12: a machine runtime folder's `socket` may be the
pinned-places service's.

Now: files-app R1: the tree gains `/users/{user}/library/trash/`, the Trash
folder, and the table the row `trash | no | yes | by the user`.

### Paths files

`config/paths.kdl` is KDL v2. Each node is `dir "<segment>" id="<id>"`
or `file "<segment>" id="<id>"`. Top-level nodes are entries of `/`. A
`dir` node's children are its entries, and a `file` node has no children.

- **Ids:** an id matches `[a-z][a-z0-9]*(-[a-z0-9]+)*`, is unique, isn't
  `root`, and doesn't end in `-fmt`. By the **id convention**, a node's id
  is its path without the leading `/`, with each `/` and `.` written as
  `-` and each placeholder as its name without braces. For example,
  `/library/settings/machine/{bundle}` has the id
  `library-settings-machine-bundle`, and
  `/system/editions/{edition-id}.img` has `system-editions-edition-id-img`.
- **Path values:** every path in the header and the make fragment begins
  with `/` and has no trailing `/`, except `SOLIBRE_PATH_ROOT`, which is
  `/`.
- **The header:**
  - `paths.h` begins with the comment
    `/* Generated from config/paths.kdl. Do not edit. */` and is guarded
    by `SOLIBRE_PATHS_H`.
  - It defines `SOLIBRE_PATH_ROOT "/"`, then one macro per node in
    document order.
  - A path without placeholders gets `#define SOLIBRE_PATH_<ID> "<path>"`,
    where `<ID>` is the id in upper case with `-` written as `_`.
  - A path with placeholders gets `#define SOLIBRE_PATH_<ID>_FMT "<path>"`,
    with each placeholder written as `%s`, in order.
  - It compiles cleanly with `-std=c17 -Wall -Wextra -Werror`.
- **The make fragment:** `paths.mk` has a line
  `SOLIBRE_PATH_<NAME> := <path>` for each macro, with the same names.
  Placeholders keep the form they have in `paths.kdl`.

Each error message is `<input>: <path>: <problem>`. `<path>` is the path
of the offending node, or of its parent when the node has no usable
segment. A node has a usable segment when it's a `dir` or `file` node
whose first argument is a string. Its path is then its parent's path
joined with that string, even when the node is malformed in another way.
A type annotation on the node or on its first argument doesn't stop it
having a usable segment, so a top-level `(t)dir "apps"` reports `/apps`.
The exception is invalid KDL, which prints `<input>: ` followed by
the parser's message. The generator reports only the first offending node
in document order, and for that node the first row of the table it breaks.

| Problem | Printed problem |
| --- | --- |
| Not a `dir` or `file` node, a missing or extra argument, a property other than `id`, a type annotation on the node or any of its values, or a `file` node with children | `malformed node` |
| No `id` | `missing id` |
| An id that breaks the id rule | `invalid id '<id>'` |
| An id that's already used | `duplicate id '<id>'` |
| A segment already used by an earlier sibling | `declared twice` |
| A segment that breaks the naming rule | `name breaks the naming rule` |
| A placeholder that isn't in the set | `unknown placeholder '<placeholder>'` |
| A top-level legacy directory | `legacy directory not allowed` |

### Kernel command line

- `solibre.edition=<edition-id>`: the edition to boot.
- `poweroff`: a bare word that the kernel passes to init as an argument.

`make run` uses the boot command line embedded in the UKI. `make run-direct`
passes the same line with `-append`.

### Disk image

`build/solibre.img` is a GPT disk of 642 MiB:

| # | Name | Type GUID | Start | Size | Filesystem |
| --- | --- | --- | --- | --- | --- |
| 1 | `solibre-boot` | `C12A7328-F81F-11D2-BA4B-00A0C93EC93B` (EFI system) | 1 MiB | 128 MiB | FAT32 |
| 2 | `solibre-main` | `0FC63DAF-8483-4772-8E79-3D69D8477DE4` (Linux data) | 129 MiB | 512 MiB | btrfs |

### Make targets

The existing targets keep their behaviour, except as listed here.

| Target | Description |
| --- | --- |
| `make run` | Build, then boot `build/solibre.img` under UEFI in a QEMU window |
| `make run-direct` | Build, then boot the kernel and initramfs directly, for kernel work |
| `make build` | Build `build/bzImage`, `build/initramfs.cpio` and `build/solibre.img` |
| `make smoke-test` | Build, then boot fresh scratch copies headless and check the logs |
| `make shell` | Interactive shell in the build container, with the vendor sources mounted read-only (R5) |

### Smoke test

`TIMEOUT` sets the limit for each boot, in seconds, and defaults to 120.

This section is replaced by the [Smoke test](../console-shell/spec.md#smoke-test)
of the console-shell spec (console-shell R38); what follows is the earlier
form.

1. **UEFI boot:** a headless boot under the firmware. QEMU is stopped at
   the line `init: booted Solibre`, at an `init: error:` line, at
   `Kernel panic`, or when `TIMEOUT` runs out. The checks are:
   - `Linux version`;
   - `init: boot loader entry: dev.efi`;
   - `init: mounted edition dev (erofs, read-only) at /system/current`;
   - `init: / contains: applications components library system users virtual volumes`;
   - `init: /library contains: caches logs settings state`;
   - `init: /virtual/runtime contains: machine users`;
   - `init: mount / btrfs rw`, `init: mount /virtual/devices devtmpfs rw`,
     `init: mount /virtual/processes proc rw`,
     `init: mount /virtual/kernel sysfs rw`,
     `init: mount /virtual/runtime tmpfs rw`,
     `init: mount /system/current erofs ro` and
     `init: mount /system/boot vfat ro`;
   - the `init: mount ` lines are exactly the seven above, in the order the
     kernel lists the mounts (`/virtual/devices`, `/virtual/processes`,
     `/virtual/kernel`, `/`, `/system/current`, `/system/boot`,
     `/virtual/runtime`), so a stray mount is caught;
   - `init: write to /system/current refused: Read-only file system`;
   - `init: booted Solibre dev on Linux`;
   - no line contains `init: error:`.
2. **Direct boot:** a direct-kernel boot of the same copy, with the boot
   command line plus ` poweroff`. QEMU is stopped at an `init: error:`
   line, at `Kernel panic`, or when `TIMEOUT` runs out. The checks are:
   - `init: boot loader entry: none`;
   - `init: /library contains: caches logs settings state`;
   - `init: booted Solibre dev on Linux`;
   - `init: powering off`;
   - QEMU exits on its own before `TIMEOUT`;
   - no line contains `init: error:`.

## Quality requirements

- **Q1:** Replaced by console-shell Q1: the UEFI smoke boot shows its first
  prompt within 120 seconds, and `make smoke-test` takes under 5 minutes
  after an up-to-date `make build`.
  Now: desktop Q5 (console-shell Q1's limit is 7 minutes).
- **Q2:** The Dockerfile builds for `linux/amd64` as well as for the
  native `linux/arm64`, and both containers provide everything R10 lists.
  Checked by building the image for both platforms and running each R10
  tool's version command in each. A full `make build` is verified on
  arm64 only.

## Constraints

- **Host:** macOS on Apple Silicon. Docker runs `myfoss-os-dev$S`, which is
  Ubuntu 24.04 at the native arch with the `x86_64-linux-gnu-` toolchain.
  Each vendor `src/` (`myfoss-os-vendor-<group>-<pkg>$S`) and `build/obj` (`myfoss-os-build-obj$S`) are Docker volumes, and final
  artifacts go to `build/` on the host. QEMU 11.1 comes from Homebrew and
  runs on the host. The scripts that start QEMU need Bash 4.4 or later
  (macOS's `/bin/bash` is 3.2, so `brew install bash`); under an older
  Bash they print `error: Bash 4.4 or later is required (brew install bash)`
  and exit 1.
- **Ubuntu 24.04 tools:** the tools are Ubuntu 24.04's: systemd 255
  (`ukify`, systemd-boot), erofs-utils 1.7 and btrfs-progs 6.6.
  - On arm64, Ubuntu's `systemd-boot-efi` ships only aa64 binaries, so the
    x86_64 ones have to come from the amd64 package.
  - `ukify` defaults to the build host's os-release, so the UKI's
    os-release is passed explicitly.
- **Kernel:** Linux 7.3.3, from `vendor/kernel/org.kernel.linux/get.sh`.
- **Init:** C, static, built with the container's cross gcc and glibc,
  since musl is out of scope.
- **Scripts:** POSIX sh, or bash where the scripts already use it.
- **The generator:** Python 3, which the container already has, with the
  pinned KDL library.
- **Conventions:** keep the existing ones: the `get.sh` per vendor
  package, the target names, the smoke test's PASS and FAIL output, and
  `gen_init_cpio` for building the archive without root.

## Assumptions

- The kernel's built-in default initramfs adds `/dev`, `/dev/console` and
  `/root` while early boot runs, and gives init its first console. It is
  accepted, and gone after the switch. Unattended decision: not chosen,
  overriding `CONFIG_INITRAMFS_SOURCE`.
- Unattended decision: `paths.kdl` is parsed with a pinned Python KDL v2
  library in the container. Not chosen: vendoring ckdl, which needs a
  bundle id that the plan leaves undecided.
- Unattended decision: the generator also writes `paths.mk`, so the
  Makefile types no hierarchy path. Not chosen: a header only, with paths
  typed in the Makefile.
- Unattended decision: every `paths.kdl` node has an explicit id, written
  to the id convention. Not chosen: optional ids, or ids the generator
  derives from the paths.
- Unattended decision: the edition scope uses `drivers/{bundle}/`, since
  an edition's drivers are built for its own kernel. The machine and user
  scopes keep `drivers/{edition-id}/{bundle}/`. Not chosen: the plan's
  same shape in all three scopes, with `drivers/{edition-id}/{bundle}/`.
- Unattended decision: the plan's `<Name>` and `<name>` become the
  placeholders `{app-name}`, `{user}` and `{volume}`. Not chosen: one
  shared `{name}`.
- Unattended decision: partitions are found by GPT partition name, and a
  name that matches twice is a boot failure. Not chosen: type GUIDs,
  filesystem labels or `root=`.
- Unattended decision: a missing `solibre.edition=` is a boot failure.
  Not chosen: defaulting to `dev`.
- Unattended decision: the UKI is found as a systemd-boot type #2 entry,
  selected by `loader.conf`, with no menu. Not chosen: a type #1 entry
  file, or a menu timeout.
- Unattended decision: boot counting is left out of this milestone. With
  nothing to mark a boot good, it would mark `dev` bad after 3 boots. Not
  chosen: naming the UKI `dev+3.efi`.
- Unattended decision: the boot partition and efivarfs are mounted
  read-only, since nothing writes them yet. Not chosen: read-write.
- Unattended decision: the edition init prints its report on every boot.
  Not chosen: only when a test flag is given.
- Unattended decision: init messages go to every active console. The
  UKI's command line is fixed, so the smoke test can't make the serial
  port the last console. Not chosen: writing through `/dev/kmsg`.
- Unattended decision: the UEFI smoke boot is stopped at the banner, and
  `poweroff` is tested by the direct boot, which is also the last boot.
  Not chosen: a second UKI that has `poweroff`.
- Unattended decision: the kernel's helper paths (`modprobe`,
  `poweroff_cmd`) and firmware path keep their defaults until the module
  loader and firmware exist. Not chosen: setting
  `CONFIG_MODPROBE_PATH=""` now.
- Unattended decision: the partitions are 128 MiB (boot) and 512 MiB
  (main), the partition wait is 10 seconds, and the edition image uses
  LZ4HC, which erofs-utils 1.7 supports.
- Unattended decision: the main partition is staged with only the
  top-level folders and mount points, the edition image with only
  `commands/org.solibre.init/`, and the manifest stub as a comment only.
  The edition id is fixed at `dev`, with no make override.
- Unattended decision: a changed Dockerfile rebuilds the image
  automatically. Not chosen: requiring `make docker-build`.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-09 | R20 | Adds the disk-assembly script and the disk layout's partition names, sizes and type GUIDs to the inputs of `build/solibre.img`. | architecture-reviewer 1 (design-1): editing the layout left a stale image in place. |
| 2026-11-09 | R20 | Replaces "the disk-assembly script" with the commands that build the UKI and assemble the image, counts the whole layout in Disk image, and adds the x86_64 UKI stub to the inputs. | spec-reviewer 1, 2 and 3 (spec-4), architecture-reviewer 1 (design-2): the script was undefined, the list left out starts and filesystems, and a changed stub left a stale UKI on the disk. |
| 2026-11-09 | R9 | Says the regex's first and last `/` belong to the pattern. | bug-reviewer 1 (spike-1): read as delimiters, the pattern matched comments and `/opt/systemd-boot-x64`. |
| 2026-11-09 | R7 | Defines a usable segment, says a node's path is used whenever it has one, and makes a type annotation `malformed node`. | spec-reviewer 2 and bug-reviewer 2 (spike-1): builds reported the parent's path for nodes that had their own. |
| 2026-11-09 | R7 | The generator reports the first offending node in document order, and the first table row it breaks. | spec-reviewer 2 (spec-5): a node can break several rules, and the message to print wasn't fixed. |
| 2026-11-09 | R7 | `malformed node` covers a property other than `id`, not a missing one, so a node without `id` prints `missing id`. | spec-reviewer 1 (spec-6): row 1 shadowed row 2 under the first-row rule. |
| 2026-11-09 | R7 | `declared twice` is reported on the later of two siblings with the same segment. | spec-reviewer 2 (spec-6): the row didn't say which sibling is the offending node. |
| 2026-11-09 | R7 | A type annotation on a node or its first argument doesn't stop it having a usable segment. | spec-reviewer 7 (spike-2): it wasn't clear whether `(t)dir "apps"` reports `/` or `/apps`. |
| 2026-11-09 | R32 | `cannot read <path>` covers both stages, and adds `cannot read the kernel version` and `path too long: <name>`. | spec-reviewer 11 (spike-1): the code had boot-failure texts the spec didn't list. |
| 2026-11-09 | R32 | `cannot read <path>` applies unless another requirement gives the read a different outcome, such as R23's `none`. | spec-reviewer 1 (spec-5): R23 and R32 gave opposite results for an EFI variable whose read fails. |
| 2026-11-09 | R32 | Rewords `path too long: <name>` in terms of what init supports and the entry or segment being appended. | spec-reviewer 3 (spec-5): the text described init's buffers. |
| 2026-11-09 | R23 | Adds the boot failure `cannot unmount /virtual/kernel/firmware/efi/efivars`. | resource-leak-reviewer 2 (spike-1): a failed unmount was ignored and efivarfs moved into the main partition. |
| 2026-11-09 | R25 | Says the main partition's mount point in messages is `/`. | spec-reviewer 3 and bug-reviewer 6 (spike-1): the spike printed the staging `/volumes`. |
| 2026-11-09 | Scope | Lists verifying the edition image as out of scope, with Secure Boot. | security-reviewer 3 (spike-1): the gap wasn't recorded. |
| 2026-11-09 | R25 | Makes the main partition's `/` its own sentence, with an example. | spec-reviewer 4 (spec-5): it read as following from the R28 exception. |
| 2026-11-09 | R36 | The UEFI boot's `init: mount ` lines must be exactly the seven listed, in the order the kernel lists the mounts. | test-reviewer 4 (rebuild-1): no check would catch an extra mount, such as efivarfs left mounted. |
| 2026-11-09 | Make targets | Lists `make shell`, which now mounts the vendor sources read-only. | spec-reviewer 8 (rebuild-1): the change to an existing target was not listed. |
| 2026-11-09 | Init message, R24, R32 | The unreadable active consoles file falls back to the console the kernel opened, and a block device with an unreadable `uevent` or a path that doesn't fit is skipped; R32 names both exceptions. | spec-reviewer 3 (rebuild-1): the design chose both behaviours and the spec said `cannot read`. |
| 2026-11-09 | R22, R23 | A value longer than 79 characters is shown cut to 79, and a loader entry longer than 127 bytes is `none`. | spec-reviewer 5 (rebuild-1): the code shortened long values and the spec didn't say so. |
| 2026-11-09 | R24, R25, R27 | Defines the format of `<devices>`, says an unreadable edition image is R32's `cannot read`, and gives R27's creation failure the R26 text. | spec-reviewer 6 and 7 (rebuild-1), bug-reviewer 2: three texts the code printed were undefined. |
| 2026-11-09 | R35, Host | A missing variable template is `error: UEFI firmware not found`, and the Host constraint names the Bash 4.4 prerequisite and its error. | spec-reviewer 1 (rebuild-2): both host-side failures were in the scripts and the README only. |
| 2026-11-10 | R38 | A build with no change runs no artifact-building step. | User request: stop re-running `gen_init_cpio`, `ukify` and the manifest's hashing on every build. |
| 2026-11-10 | R20, R38 | The systemd-boot binary and the UKI stub are checked by the hash of their content on every build, not by time. | bug-reviewer 3 (build-cache-1): a switch of branch could put an older image layer's files back with an older time and leave a stale boot loader in the disk. |
| 2026-11-10 | R14, R32, Smoke test, Q1 | R14's entries come from console-shell R17; R32 starts the console shells instead of idling; the Smoke test section and Q1 are replaced by console-shell's. | console-shell R38. |
| 2026-11-13 | R18 | The main partition gains the folders `library/settings`, `library/settings/machine` and `library/settings/machine/org.solibre.display`, and the file `display.kdl` in the last. | display-core R58, R57 |
| 2026-11-13 | R20 | `src/services/org.solibre.display/display.kdl` is an input of `build/solibre.img`. | display-core R58, R57 |
| 2026-11-13 | R36 | Each of the smoke test's boots runs on its own fresh scratch copy of `build/solibre.img`. | display-core R58, R43: the second smoke boot needs the shipped settings, which a copy the first boot changed doesn't have. |
| 2026-11-13 | Make targets (`make smoke-test` row) | The row says the target boots fresh scratch copies headless and checks the logs. | display-core R58, R43. |
| 2026-11-13 | Assumptions (`poweroff`) | The direct boot is the last boot, not the second. | display-core R58, R43: the smoke test gains a second UEFI boot before it. |
| 2026-11-14 | The container, R11, Assumptions (host) | The image and volumes are given with `$S`, the checkout suffix (empty in the main checkout). | parallel-checkouts R27: each worktree has its own Docker names. |
| 2026-11-16 | R18 | The main partition also holds the file `library/settings/machine/org.solibre.display/startup.kdl`, a copy of `src/services/org.solibre.display/startup.kdl`, mode 0644. | scene-workers R57. |
| 2026-11-16 | R20 | `src/services/org.solibre.display/startup.kdl` is an input of `build/solibre.img`. | scene-workers R57. |
| 2026-11-15 | Out of scope, Formats, tree, R26 | The settings API leaves Out of scope; the config server stores program-written settings; the tree lists `/virtual/runtime/machine/{bundle}/socket`; R26's roots go to `config`. | config-service R68. |
| 2026-11-28 | Q1 | A `Now: desktop Q5` line: console-shell Q1's limit is 7 minutes. | desktop R67 (rebuild-1 entry 1). |
| 2026-12-05 | R12 | R12's container without added capabilities is replaced: the checkout instance's container holds `CAP_SYS_ADMIN` and `CAP_NET_ADMIN` (two-instances R17), so read "the container" as each make step, which holds Docker's default set (R21); the build still creates no loop device and mounts nothing, the overlays being the sandbox setup's. | two-instances R43. |
| 2026-12-13 | R38 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | Scope, Definitions, R1, R2, R4, R8, R18, R20, The hierarchy standard, Change log | Paths moved by source-layout. | source-layout R14, R15. |
| 2026-12-14 | Names and citations | Renamed by source-layout. | source-layout R36. |
| 2026-12-14 | The tree, data kinds | Gain `/users/{user}/library/trash/` and a `trash` row in the data kinds, each with a `Now: files-app R1` line. | files-app R1. |
| 2026-12-21 | The tree | The machine runtime folder's `socket` line names the pinned-places service's too, with a `Now: pinned-folders R12` line. | pinned-folders R12, R47. |
| 2026-12-21 | Kinds and scopes, The tree | Each gains a `Now: file-libraries R29` line: the kind `icons`, and the components shape's `icons/{bundle}/`. | file-libraries R29. |
