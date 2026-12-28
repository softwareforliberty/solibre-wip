# Design: shared-store

## Kind of software

Build and test tooling: the Makefile, host scripts in Bash and POSIX sh,
and one new Python tool, `tools/store`, run in the build image. The
general architecture page applies, scaled to scripts: each job in one
script or module with its I/O at the edges, and the one piece with real
logic, the keys, a pure module. Nothing under `src/` changes.

## Approach

Four moves, each in the one place that owns it:

1. **Built things move into the store** (ADR 0006, which replaces 0004). `tools/store` is the
   only code that reads keys, stages, publishes, marks use and trims. The
   Makefile calls it for each unit, program, native build and test record,
   and keeps in the work volume only a small **key file** per unit and
   program, so make's staleness stays make's: a key file is rewritten
   whenever its recipe runs, and a fragment beside it names its entry as a
   prerequisite with an empty rule, so an entry trimmed away rebuilds its
   unit (R22, R34). Units are made per kind, not per program, so the 131
   `worker.o` of one tree become one unit per kind before the store
   dedupes them further (R21). Native builds are configured with the
   prefix the Makefile already uses, `/os/build/obj/<name>/prefix`, the
   same in every checkout, install under the stage, and are published from
   there; that path becomes a link to the entry. The key never covers the
   entry's own path, which the settings files would otherwise name.
   **Target builds** go the same way (R42 to R45): each package's stamp
   rule runs `store build`, its stamp becomes the package's key file, and
   every build system is driven to install under its prefix in the stage
   (table under Build, target half). Our bundles' objects and programs
   are units and programs like the tests' (R46).
2. **make's staleness against entries:** an entry's files carry the time
   it was built, which says nothing about this checkout, so no rule relies
   on a file reached through a link into the store to say it is out of
   date. A rule built from an entry depends on its key file, which its
   rule rewrites every time it runs, or on a digest or bundle file
   installed from it with `install-if-changed.sh`, which keeps its time
   when the bytes are the same (R45).
3. **Vendor sources and clang-tidy's cache move into the store** (ADR
   0006): a folder per pin under `vendor/`, named and mounted by
   `scripts/vendor-folders.sh` alone, filled by `scripts/fill-vendor.sh`
   through `store vendor fill`, which fills a stage and renames it into
   place, so no container ever mounts a vendor folder writable; and
   `tidy-cache/`, mounted writable at `/tidy-cache` where the volume was.
4. **Every run owns its throwaway things** through one sourced library,
   `scripts/cleanup.sh`, which sets the only traps in the project; a gate
   copy reads its checkout's work volume through an overlay tree volume
   (ADR 0005); the floor is one script every entry point calls first.

Alternatives considered, besides those in the ADRs:

- **Units per program, deduplicated by a lock alone:** every one of a
  kind's programs would preprocess the same source to find its key, about
  five times the work on a cold tree.
- **Symlinks to entries as make's targets** (`make -L`): make would read
  the entries' times, and every run on an old entry would rebuild it.
- **Touching entries to mark use:** changes an entry after it is written,
  and its time would make every unit naming it look stale; use stamps are
  separate files.
- **Keeping ccache under the store:** two caches of the same objects with
  two caps; the store's key already skips every compile ccache would.
- **Measuring Docker's disk with `docker system df`:** it reports use, not
  free space.
- **Keeping kbuild's tree per checkout for incremental kernel builds:**
  the kernel's tree is the largest build tree a work volume holds, and the
  kernel changes only with its pin or `config/kernel.config`; a full build
  on such a change, once for every checkout, is the cost (R44).
- **Seeding a miss's stage with a copy of the nearest entry's build
  tree:** every kernel entry would then hold a build tree, gigabytes each,
  to save minutes on a config change.
- **The build image's id in a target build's key:** every Dockerfile
  change, such as a new lint tool, would rebuild the kernel and every
  library; the Tool identities of what each build runs cover what changes
  its output.

**Facts this design hangs on,** each proven by the first entry of the batch
that needs it (rebuild plan), which stops for a decision if it fails:

- **F1:** Docker Desktop's `local` volume driver mounts
  `--opt type=overlay --opt device=overlay --opt
  o=lowerdir=<A>,upperdir=<B>/upper,workdir=<B>/work`, where `<A>` and `<B>`
  are other volumes' `Mountpoint`s in its VM, when a container mounting it
  starts, with no capability in the container. If not: a decision between
  an in-container overlay (`CAP_SYS_ADMIN`) and a persistent gate volume
  per checkout.
- **F2:** GCC 12 and Clang 18, compiling with `--coverage -c -o
  /store/stage/<name>/<key>.o`, write `<key>.gcno` beside the object and
  name its counters `/store/stage/<name>/<key>.gcda`, so that at run time
  `GCOV_PREFIX=<folder> GCOV_PREFIX_STRIP=3` writes `<folder>/<key>.gcda`.
- **F3:** Docker 29.9.3 on this machine, given Subpath mounts of
  `myfoss-os-store`: (a) with `,readonly`, shows the folder's files at the
  target and fails every write there with a read-only file system; (b)
  without it, writes reach the folder in the volume; (c) starts a
  container with 24 of them, one a folder named like
  `org.kernel.linux@6.1.2-0123456789ab`, about as fast as with one; and
  (d) refuses to start a container whose folder is missing (the message
  is recorded); and (e) `docker inspect` of a running container shows each
  Subpath mount's folder (in `.HostConfig.Mounts`). If (a), (b) or (c)
  fails: a decision on whether to go back to a volume per pin (ADR 0004)
  for the vendor sources. If (e) fails, Prune keeps every vendor folder
  while any running container mounts `myfoss-os-store`.

## Components

### Floor (`scripts/disk-floor.sh`, POSIX sh, host)

- **Job:** R1 to R3: give the Refusal when the host disk holding the
  checkout (`df -Pk`) or Docker's disk (`df -Pk /` in a throwaway
  container of the image) is under the floor.
- **Depends on:** `df`, Docker, Cleanup, `container-name.sh`.
- **Interface:** `disk-floor.sh [<image>]`: Docker's disk is measured only
  when `<image>` is given and exists. Exit 0, 1 (Refusal), 2 (bad
  `SOLIBRE_DISK_FLOOR_GB`).
- **Entry points:** the script, run first by the Makefile's `docker-image`
  and `docker-build` recipes and by the `main` of `check`, `audit`,
  `test-one` and `smoke-test.sh` (the last with no image).

### Cleanup (`scripts/cleanup.sh`, POSIX sh, sourced)

- **Job:** R4 and R6 for whoever sources it: one trap on `EXIT`, `INT`,
  `TERM` and `HUP`, and the removals, in order: registered calls, the
  containers named `myfoss-os-*-p<pid><suffix>` of the calling shell, the
  registered volumes (last first), then `CLEANUP_DIR` and registered paths.
- **Depends on:** `docker` only when given a suffix.
- **Interface:** `cleanup_init [<suffix>]` sets the traps and
  `CLEANUP_DIR` (a `mktemp -d` folder every temporary file of the run goes
  under); with a suffix, containers are removed too, so it works without
  Docker inside containers. `cleanup_volume <name>`, `cleanup_path
  <path>`, `cleanup_call <function>`. Signal traps `exit 129`, `130`,
  `143`; the `EXIT` trap keeps `$?`.
- **Entry points:** its four functions and `CLEANUP_DIR`. Sourced by every
  script R4 names, by `fetch-release.sh` and `mkdisk.sh`, by the `dev`
  command shell in the gate's container, and by the Makefile's `DOCKER`,
  `DOCKER_RW` and `DOCKER_IT` (`. scripts/cleanup.sh && cleanup_init
  '$(CHECKOUT_SUFFIX)' && docker run …`), whose names already carry the
  recipe shell's pid. `step-times.sh` keeps its output under `CLEANUP_DIR`.
  `install-if-changed.sh` sources it too, so the tests that copy that
  script into a scratch tree copy `cleanup.sh` beside it.

### Image builder (`scripts/build-image.sh`, POSIX sh, host)

- **Job:** R7: build a tag, then remove the image it named before if that
  image is left untagged and no container uses it.
- **Interface:** `build-image.sh <tag> [<docker build option>...]`,
  printing what `docker build` prints with the options given. It always
  passes `--provenance=false`: BuildKit's provenance attestation gives
  every build a new image id, which keys R26's records, so the same
  content must give the same id.
- **Entry points:** the script, run by the Makefile's `docker-image` and
  `docker-build`, `check`, `audit` (both images) and `test-one`.

### Vendor folders (`scripts/vendor-folders.sh`, `scripts/fill-vendor.sh`, POSIX sh, host)

- **Job:** R10 to R13, R47, R48. `vendor-folders.sh` forms each folder's
  name and mount, and `tidy-cache/`'s mount, the only Subpath mounts (it
  replaces `vendor-volumes.sh`); `fill-vendor.sh` asks `store
  vendor missing` which of the checkout's folders the store lacks, in one
  offline container mounting the store, then fills only those in one
  online container mounting the checkout and the store, where the
  Makefile's `_vendor` runs `store vendor fill <folder> -- sh <package
  dir>/get.sh` for each. `fetch-release.sh` writes into `VENDOR_SRC` when
  it is set (the stage `store vendor fill` gives it), else into `<package
  dir>/src` as before; no `get.sh` changes, so no folder's name does.
- **Depends on:** Docker, Cleanup, `container-name.sh`, Store (`vendor`),
  `fetch-release.sh`.
- **Interface:** `vendor-folders.sh <package dir>...` prints `<package dir>
  <folder>` lines; `vendor-folders.sh --mounts <package dir>...` prints,
  for each, `--mount` and its read-only Subpath mount, one a line, which
  `$(shell …)` joins into words; `vendor-folders.sh --tidy-cache` prints
  `--mount` and the writable Subpath mount of `tidy-cache/` at
  `/tidy-cache`, likewise. A `<package dir>` may be another worktree's.
  `fill-vendor.sh <image> [<package dir> <folder>]...`.
- **Entry points:** both scripts. The Makefile reads `vendor-folders.sh`
  twice (`$(shell …)`, host half only: names for `vendor`, mounts for the
  `DOCKER` variables); `check`, `audit`, `test-one`, `prune-checkouts.sh`,
  `check-cleanup` and `migrate-store` call it rather than form a name or
  mount.

### Store (`tools/store`, Python 3)

- **Job:** R11 to R13, R16 to R23, R26, R28, R33 to R36, R42 to R46,
  R48: the store's layout, keys, stage and publish, use stamps, records,
  locks, trimming, and filling and removing vendor folders. Every command
  first makes the store's top folders that are missing, `tidy-cache/`
  and `vendor/` among them, so a Subpath mount of either finds it.
- **Depends on:** the standard library; the compilers it is given.
- **Interface:** `python -m tools.store --store <dir> <command>`:
  - `compile --unit <key file> --deps <dep file> -- <compiler> <arg>...`:
    preprocesses (`-E`, writing the header list to `<dep file>`), forms the
    object key, and on a miss compiles in a stage folder to `<key>.o` and
    publishes; then writes the key file and its fragment, and marks use.
    On a miss it prints the compile command, as make printed it before.
  - `link --program <key file> --exe <path> [--archive] -- <compiler or
    ar> <arg>...`: arguments ending `.key` stand for their objects; forms
    the program key, links (or with `--archive`, runs `ar`) on a miss,
    then replaces `<path>` by a link to the entry's file in one rename,
    and writes the key file and fragment. A shared library is a program
    linked with `-shared`.
  - `build --name <name> --prefix <link> --stamp <key file> [--input
    <file>]... [--text <string>]... [--tool <command>]... [--after <key
    file>]... -- <command>`: a native or target build. The key covers the
    command's text, each input's content, each text, each tool's Tool
    identity and each `--after` key. On a miss it takes the
    key's lock (waiting), looks again, and runs `<command>` in an empty
    build folder of the stage with `STORE_PREFIX` (`<link>`'s absolute
    path), `DESTDIR` (the stage's install root) and `STORE_BUILD` (the
    build folder), then publishes `$DESTDIR$STORE_PREFIX`; either way it marks
    use, replaces `<link>` by a link to the entry, and writes the key file
    and its fragment.
  - `notes --program <key file> --into <folder>`: links the coverage notes
    (`<key>.gcno`) of each of the program's objects into the folder a run's
    counters go to, so gcov reads each `<key>.gcda` beside its notes (R23).
    `compile` and `link` also take `--key-text <text>`, any number: text the
    key covers besides what their arguments say, such as what decides how a
    compiler plugin instruments (the audit's Mull key).
  - `records todo --data <sum file> --image <id> <program key file>...`
    prints the programs with no pass record, and marks the rest used;
    `records pass <program key file> --data … --image … [--file <f>]...`,
    or `records pass --key <key> [--file <f>]...` for a record under a key
    the caller formed, such as a coverage report's; a record is never
    changed, so a second pass under a key keeps the first;
    `records show --data … --image … --name <file name> <program key
    file>...` prints, for each program, its record's key and that record's
    file of the name, or `-`, in one call;
    `records file <key> <name>` prints a record's file, nothing if it has
    none;
    `records key [--text <s>]... [--file <f>]...` prints a key.
  - `lock <name> -- <command>`; `trim [--cap-gb <n>]`; `size`. `trim`
    and `size` read only the entry folders. `init` does only what every
    command does first: makes the top folders.
  - `vendor missing <folder>...` prints each folder `vendor/` lacks.
    `vendor fill <folder> -- <command>` takes the lock `vendor-<folder>`
    (waiting); with the folder present it runs nothing; otherwise it runs
    `<command>` with `VENDOR_SRC` an empty folder of a stage, and on
    success renames that folder to `vendor/<folder>`; on failure it
    publishes nothing and passes the status. `vendor prune [--dry-run]
    --keep <folder>...` removes each folder of `vendor/` not kept, each
    under its lock, through `entries.discard`, printing `vendor <folder>`;
    with `--dry-run` it only prints.
  Exit 0; the compiler's status when it fails; 2 for usage, with
  `store: <message>`.
- **Entry points:** `python -m tools.store`, and the package `tools.store`,
  which re-exports `key`'s functions for the unit tests. Its modules:
  `key` (pure: `object_key`, `program_key`, `build_key`, `record_key`,
  `key_args`, which drops the output and preprocessor arguments of R17),
  `entries` (the file system: layout, `staged()`, `publish`, `find`,
  `use`, `lock`, `discard`, `trim`, `size`), `vendor` (the vendor
  folders, through `entries`' layout, stage, lock and `discard`),
  `units` (compile a unit into an entry), `programs` (link a program from
  object entries), `builds` (native and target builds), `records` (the
  tests' pass records), `trim` (the cap and the order of removal), `marks`
  (`use`: one pass that marks the entries a work folder's stamps and key
  files name), `identity` (a tool's identity for a key), `errors`, and
  `cli`. `discard(path)` is the one way anything leaves the store: it
  renames `path` into a fresh `trash/<unique>/` and deletes only that
  folder.

### Build, container half (Makefile)

- **Job:** the test tree (R25, R29), units, programs, native builds and
  records through the Store; counters in the run's folder (R23).
- **Interface:** as before (`_test`, `_c-tests`, `_cxx-coverage`,
  `_c-test-programs`, `_test-one`, `_print-test-programs[-of]`,
  `_update-references`, `_update-fuzz-seeds`, `_vendor`), plus the
  variables `STORE` (default `/store`), `COUNTERS` (the run's counters
  folder; callers pass a `mktemp -d`) and `SOLIBRE_IMAGE_ID`. Under
  `TEST_OBJ`: `<kind>.flags`; `<kind>.objs/<source stem>.key`, `.d` and
  `.entry.d`; `<kind>/test_<name>` (a link), `.key`, `.link`, `.entry.d`;
  `test-data.sum`. A program runs with `GCOV_PREFIX=$(COUNTERS)/<program>
  GCOV_PREFIX_STRIP=3`, and gcovr reads that folder beside links to its
  objects' `.gcno`. `_prune-tests` (R29) keeps only the current kinds'
  files and `TEST_OBJ`'s siblings R25 names. `<name>-native/prefix` is a
  link to the native build's entry; its build tree is the stage's.
- **Entry points:** the `_`-goals above.

### Build, target half (Makefile)

- **Job:** R42 to R46: the target builds and our bundles' builds through
  the Store, and what `make build` assembles from them, as before.
- **Interface:** the goals `_compile`, `_build` and `_fuzz-<name>` as
  before. For each package, `$(OBJ)/stamps/<name>` is its key file (it
  was an empty stamp) and `$(OBJ)/<name>/prefix` its link, which the
  variables that named the old work folder's prefix now name (for the
  sysroot, `$(TOOLCHAIN)/sysroot`; for the kernel, `$(OBJ)/kernel/prefix`
  holding `bzImage`, `gen_init_cpio` and `config`). Each stamp rule keeps
  its prerequisites and adds its fragment; its recipe is one `store
  build`, with `--input` for `get.sh`, `build.mk`, the settings file and
  each config file and script, `--tool` for what it runs, and `--after`
  for the stamps Bash, toybox and the sysroot waited on; a library's key
  instead covers the digests of the Links it builds on, and the
  toolchain's and libc++'s, as `--input` files, since those are what make
  already waits on, and a dynamic link's key covers the digests it needs
  through `--key-text`; then it installs its bundle files and
  digest from the link with `INSTALL_TO`, as before. The kernel's rule
  loses `FORCE`; `build/bzImage` and `build/initramfs.cpio` depend on the
  kernel's stamp, not on files through its link. Our bundles' objects are units of a kind per bundle
  (`<bundle>.objs/`, its flags file the kind's), and their programs,
  shared libraries and archives go through `store link`; the fuzz
  harnesses are kind `fuzz`.
- **How each build system lands in an entry** (`$S` the stage's build
  folder, `$P` `STORE_PREFIX`, `$D` `DESTDIR`):

  | Packages | Driven as |
  | --- | --- |
  | kernel | `make -C <src> O=$S` with the fixed `KBUILD_BUILD_*`: defconfig, merge of `config/kernel.config`, `olddefconfig`, `check-kconfig.sh`, `bzImage`; the three files copied to `$D$P` |
  | kernel headers | `headers_install O=$S/obj INSTALL_HDR_PATH=$D$P` |
  | musl, mtdev, libunibreak, Bash | `configure --prefix=$P` run in `$S`, `make`, then `make install DESTDIR=$D` where the package installs (musl's `syslibdir` under `$P`), or the built files copied to `$D$P` (Bash) |
  | toybox | its sources copied into `$S` with our config, built there, files copied to `$D$P` |
  | libc++ (target and native) | CMake with `-B $S -DCMAKE_INSTALL_PREFIX=$P`, Ninja, `cmake --install` with `DESTDIR=$D` |
  | Meson libraries (and their native builds) | `meson setup $S --prefix=$P`, `compile`, `install --destdir $D`; libinput's library folder, which lies outside its prefix, is moved from `$D` to `$D$P/libdir` and read from there |
  | sysroot, SheenBidi, xkeyboard-config, fonts | the files the rule makes today, written or copied under `$D$P` |

  A path a build records (musl-gcc's specs, pkg-config files) is its
  link's `/os/build/obj/…` path, the same in every checkout, which reaches
  the entry the checkout's stamp names.

### Build, host half (Makefile)

- **Job:** R1 (`docker-image` runs Floor, then Image builder), R4 (the
  `DOCKER` variables), R10 and R11 (`VENDOR_MOUNTS` from `vendor-folders.sh
  --mounts`; `vendor` runs fill-vendor with `vendor-folders.sh`' names),
  R14, R16 (every container mounts `myfoss-os-store` at `/store`), R34
  (`trim-store`), R47 (every target whose recipe runs a `DOCKER` variable
  depends on `vendor`; `trim-store` runs its one container with `docker
  run`, mounting only the store, not through a `DOCKER` variable, and
  depends on neither `vendor` nor `docker-image`).
- **Entry points:** the public targets, unchanged in name, plus
  `trim-store`.

### Gate (`scripts/check`), Test one (`scripts/test-one`)

- **Job:** as before; now Floor and Cleanup first, Image builder,
  `dev_obj` mounting the store and passing `SOLIBRE_IMAGE_ID`, no ccache
  (R24), vendor mounts from `vendor-folders.sh --mounts`, and
  `vendor_ready`, which `dev_obj` calls first as it calls `image_ready`,
  running fill-vendor once a run, so a run that starts no such container
  fills nothing (R47; `fetches_vendor` goes); `scripts/tidy-one`, which
  lints through the gate's `dev_obj`, gets both. clang-tidy's cache by
  `vendor-folders.sh --tidy-cache` (R48), which `dev_obj` mounts after
  `vendor_ready` has made the store's top folders; trimming after `tests` and
  after test-one's programs (R34), and in a gate copy the tree volume as
  `OBJ_VOLUME` (R30). `dev`'s command shell keeps its scratch through
  Cleanup. test-one builds in `gate_test_folder` (R25), runs with records
  off (R27), and maps a header to programs through the units' `.d` files,
  then `_print-test-programs-of`.
- **Entry points:** as gate-speed-2 lists; `set_names` sets `TREE_VOLUME`
  and `RUN_VOLUME` too.

### Tree volume (`scripts/tree-volume.sh`, POSIX sh, host)

- **Job:** R30: make a gate copy's run volume (with `upper/` and `work/`)
  and its tree volume over the checkout's work volume (F1).
- **Interface:** `tree-volume.sh <image> <work volume> <run volume> <tree
  volume>`; the caller registers both volumes with Cleanup first, run
  volume then tree volume, so the tree volume goes first.
- **Entry points:** the script, run by the Gate's `main` when
  `VIBES_GATE_CHECKOUT` is set.

### Audit (`scripts/audit`, `scripts/scan-dev-image`)

- **Job:** as before; now Floor and Cleanup first (every temporary file
  under `CLEANUP_DIR`; `disk_manifest`'s restore through `cleanup_call`),
  Image builder, the Gate's `vendor_ready` (through `dev_obj`, and on its
  `--obj-volume` path) and vendor mounts from `vendor-folders.sh
  --mounts` (R47), a run volume for the Mull
  reports, Mull builds in
  `tests/mull` (R25) with pass records through `records` (R28), trimming
  after `c mutation tests`, removing `shell-parts` and `mutants/` (R9),
  and the store mounted read-only where it runs the gate's programs.
- **Entry points:** its functions, sourced by `scan-dev-image` and tests.

### Smoke test (`scripts/smoke-test.sh`)

- **Job:** as before; Floor (host disk) first, and its scratch folder and
  QEMU's stop through Cleanup.

### Prune (`scripts/prune-checkouts.sh`)

- **Job:** R36 to R39, beside what it does today. Known names are
  Interfaces' table. The kept vendor folders are this checkout's
  `vendor-folders.sh` run over each live worktree's package dirs, plus
  each folder a running container's Subpath mounts name (`docker inspect`,
  F3 (e)); if any worktree's names fail, Prune passes no folder to remove
  and prints R36's line. One container of the image, mounting the store
  whole, runs `store vendor prune --keep` (with `--dry-run` under
  `DRY_RUN`), which also makes the top folders; the tidy-cache owners'
  step comes after it and mounts `vendor-folders.sh --tidy-cache` (R48).
  With no store volume, neither step runs. A run or tree volume is live
  while `kill -0` finds its pid.

### Copy cleanup (`scripts/check-cleanup`)

- **Job:** R8, unchanged in logic: run and tree volumes carry the copy's
  suffix, and the store carries none. With no store volume it skips its
  tidy-cache step; otherwise one container mounting the store whole runs
  `store init`, then the step mounts `vendor-folders.sh --tidy-cache`
  (R48).

### Migration (`scripts/migrate-store`, Bash, host)

- **Job:** R40. Sizes from one `docker system df -v`; the old vendor
  names start with `myfoss-os-vendor-` (`<prefix>`), spelled here alone: this
  checkout's are `<prefix><group>-<pkg>$S`, the volumes by pin
  `<prefix><group>-<pkg>-<VERSION>-<hash>`, with no suffix. Before
  removing `myfoss-os-tidy-cache`, one container mounting it read-only and
  `vendor-folders.sh --tidy-cache` (after `store init`) copies the files
  `tidy-cache/` lacks.

## Boundary types

- **Key:** 64 lowercase hex digits. Every key's text starts with a format
  line (`solibre-store 1 <kind>`), so a layout change never reads an old
  entry.
- **Entry:** `<store>/<objects|programs|builds|records>/<key[0:2]>/<key>/`,
  a folder: an object holds `<key>.o` and, with coverage, `<key>.gcno`; a
  program `program` (or the library or archive) and `objects` (its object
  keys); a native or target build the tree under its prefix; a record
  `passed`, and `cov.json` or `report.txt` when given.
- **Use stamp:** `<store>/used/<key>`, its time the last use.
- **Stage:** `<store>/stage/<name>/`, owned by one Store process, removed
  on its every exit path; `trim` also removes stages a day old (a killed
  container's).
- **Trash:** `<store>/trash/<unique>/`, made and deleted by one `discard`
  call; `trim` also removes trash folders a day old.
- **Key file:** the key and a newline, in the work volume; its `.entry.d`
  is `<key file>: <entry path>`, read with `-include`, under the rule
  `$(STORE)/%: ;`.
- **Vendor folder:** `<store>/vendor/<pkg>@<VERSION>-<hash>/`, as R10,
  holding the sources as `fetch-release.sh` leaves them; its name and
  mount formed in `vendor-folders.sh` only. Not an entry: no key, no use
  stamp.
- **`tidy-cache/`:** `<store>/tidy-cache/`, laid out as shared-tidy-cache
  left `myfoss-os-tidy-cache`; written by `tidy-cached.sh` and
  `tidy-cache-owners.sh`, never read by the Store.

## Flows

- **A unit (R17, R20 to R22, R35):** make finds `<kind>.objs/<s>.key`
  older than its source, a header in its `.d`, `<kind>.flags`, or its
  entry missing → `store compile`: preprocess with the header list, key,
  `find`; on a miss, `lock` the key, `find` again, compile in a stage,
  rename into place (a rename that finds the entry there discards the
  stage); write the key file and fragment; stamp use.
- **A program (R18, R22):** make finds `<prog>.key` older than a unit key
  file, `<prog>.link`, or its entry missing → `store link`, as a unit.
- **A native or target build (R19, R42 to R45):** make finds its stamp
  older than a prerequisite (pin, `build.mk`, settings, config file, a
  stamp it builds on) or its entry missing → `store build`: key, `find`;
  on a miss, `lock` the key (waiting), `find` again, run the command in
  the stage as the table above says, publish; on any path, stamp use,
  rewrite the link, the stamp and its fragment → the recipe installs its
  bundle files and digest from the link, unchanged bytes keeping their
  times → rules built on the stamp run, and hit unless their own inputs
  changed.
- **A test run (R23, R26):** `records todo` lists the programs to run (all
  with `TEST_ALL`); each runs with its counters in `$(COUNTERS)`; gcovr
  makes its `cov.json`; a pass `records pass`es it with that file. The
  report key is `records key` over the programs' record keys, `gcovr.cfg`
  and `gcovr --version`; a kept report is printed, else made and, when it
  passes, recorded.
- **A gate run in a copy (R30, R31, R34):** Floor → Cleanup → Image
  builder → `set_names` → `tree-volume.sh` → the checks, every `dev_obj`
  mounting the tree volume at `/os/build/obj` and the store at `/store` →
  `tests` ends with `store trim` → exit: containers, tree volume, run
  volume, `CLEANUP_DIR`.
- **Vendor (R11 to R13, R47):** `make vendor`, or `vendor_ready` in the
  gate's, test-one's, tidy-one's or the audit's first `dev_obj` →
  fill-vendor: `store vendor missing` offline (none:
  done) → one online container, `_vendor` with `VENDOR_FILL` the missing
  ones, each `store vendor fill <folder> -- sh <dir>/get.sh`: lock, look
  again (present: done, the waiter's case), `get.sh` into the stage's
  `VENDOR_SRC`, rename → every later container mounts the folder
  read-only.
- **Trim (R33, R34):** `store trim` takes the `trim` lock without waiting
  (held: return); sums entry sizes; if over 90% of the cap, `discard`s
  entries oldest use first, skipping uses in the last hour, until under 80%
  (store-trim-interval R3);
  prints R33's lines.
- **Prune (R36 to R39), migration (R40):** host only, through Docker's
  listings, removing nothing under `DRY_RUN` or without `--remove`.

## State and concurrency

- **The store** is shared by every container of every checkout at once.
  Entries are only created by rename and removed by `discard`'s rename
  into a trash folder of its own, so readers see whole entries and no two
  deletes share a tree. Locks (`fcntl.flock` on
  `locks/<name>`) only save work, never decide correctness: two compiles of
  one key may both run, and the second rename finds the entry and drops its
  stage. A run that loses an entry to a trim between make's check and its
  read fails once and rebuilds it next run; trim never takes an entry used
  in the last hour, so this needs a checkout idle that long. `store
  build` alone waits on its key's lock (R44), so a second checkout never
  builds the kernel beside the first; its stage, the package's whole
  build tree, lives only while it builds.
- **A vendor folder** is written only as a stage, under its lock, and
  never after its rename; `vendor prune` removes it under the same lock,
  and only when no live checkout pins it and no running container mounts
  it, as Docker listed them when Prune started.
- **`tidy-cache/`** is shared as `myfoss-os-tidy-cache` was
  (shared-tidy-cache's appends and owner lists).
- **A work volume** is its checkout's; its gate copies read it through a
  tree volume while the checkout may write it (ADR 0005). Its test tree is
  shared by the gate and test-one in the checkout; every link is replaced
  by rename, and pruning removes only what no current program owns.
- **Run and tree volumes, `CLEANUP_DIR`, stages:** one owner each.

## Errors

- The Store prints `store: <message>` and exits 2 on misuse; a failed
  compile or link passes the compiler's output and status through, and
  publishes nothing; a failed native build likewise.
- Floor and Cleanup print the spec's lines; Cleanup never changes a status.
- `tree-volume.sh` failing fails `scripts/check` with `could not make the
  copy's tree volume:` and Docker's message, so a broken overlay is never
  hidden by a build in the wrong volume.
- fill-vendor: a `get.sh` failure fails `make vendor` (or the run that
  filled first) with its message; no folder is published (R13).

## Dependencies

None new: Python's standard library (`hashlib`, `fcntl`, `os`,
`subprocess`), Docker's `local` volume driver and the VM kernel's
overlayfs (F1), gcov's `GCOV_PREFIX` (F2), Docker's `volume-subpath`
mounts, Docker Engine 26 or later (F3). ccache is no longer used, and
can leave the Dockerfile in a later task.

## Testing

Every bats file runs in the build image with stand-in `docker` and
compilers where it says so; new tests name `Covers: shared-store R<n>`.

| File | Tests |
| --- | --- |
| `tools/store/tests/` (pytest) | `key`: each input of R17 to R19 changes the key, output and preprocessor arguments don't; `entries`: publish by rename, a lost race drops its stage, `staged()` removes its stage on success, exception and SIGTERM; `trim`: order, 90%, the hour's grace, the lock, R33's lines, vendor folders and `tidy-cache/` never counted or trimmed; `records`; `vendor`: `missing`, one fill of two at once runs the command once, a present folder runs nothing, a failure publishes nothing and leaves no stage, `prune` keeps what it's given and waits on a fill's lock, `--dry-run`; `discard`: two at once each delete only their own trash folder; every command, `init` among them, makes the top folders; the CLI's usage errors |
| `disk_floor.bats` | R1's two places with stand-in `df` and `docker`, the Refusal, R2's values, no container started |
| `cleanup.bats` | R6's statuses per signal, order of removal, a failed removal's line, nested sourcing keeps one trap |
| `<script>.bats` of each R4 script | three tests each (R5): success, failure, INT and TERM sent once the stand-in `docker` has started, then waiting on the pid; nothing left in `CLEANUP_DIR`, no `rm -f` of a container or volume missing from the stand-in's log |
| `build_image.bats` | R7 with a stand-in `docker` |
| `vendor_folders.bats`, `fill_vendor.bats`, `fetch_release.bats` | R10's names and read-only mounts, for another worktree's package dirs too; `--tidy-cache`'s writable mount; R11: every vendor mount read-only (other writes are `store-writes`' to forbid), nothing started online when none is missing; R12 with two real fills of a scratch package at once into one scratch store through `store vendor fill`; R13; `VENDOR_SRC` |
| `make_targets.bats`, `check_*.bats`, `test_one.bats`, `tidy_one.bats`, `audit.bats` | R47: fill-vendor once, before the first container that mounts vendor folders, and none in a run (such as `--only` of a check with no container) that starts none; `trim-store` neither fills nor depends on `vendor`; R48's mount where `myfoss-os-tidy-cache`'s was |
| `make_test_cache.bats` | rewritten for units per kind and the store (R21, R22 keep test-scaffolding R30, R31's cases), records (R26), counters (R23), pruning (R29), test-one (R27) |
| `make_native_store.bats` (new) | a stand-in native build: a miss builds once, a second work volume hits, a changed `build.mk` misses (R19) |
| `make_target_store.bats` (new) | real make and Store with two stand-in packages, B built on A, each with a `get.sh`, a config file and a command that counts its runs: a second work volume builds neither; a changed config of A builds A and B, of B builds B alone; a changed pin likewise; an entry removed builds its package alone; nothing changed rewrites no file; a failing command publishes nothing; two builds of one key at once run the command once (R42 to R45) |
| `make_bundle_store.bats` (new) | a stand-in bundle of two sources, a shared library and an archive: a second work volume compiles and links nothing, a changed source compiles one unit and relinks (R46) |
| `check_copy_tree.bats` (new) | `tree-volume.sh`'s calls with a stand-in `docker`; R30's acceptance on a real overlay is the overlay batch's F1 entry, run by hand on the machine and recorded |
| `prune_checkouts.bats`, `check_cleanup.bats` | R36 to R39 (vendor folders through `store vendor prune`; a running container's folder kept; unreadable pins remove none), R8 (the store kept); R48 with no store (no tidy step, no line) and with a store lacking `tidy-cache/` (a store command runs before the tidy mount) |
| `migrate_store.bats` (new) | R40 with a stand-in `docker`, the tidy-cache copy before its removal |
| `readme.bats` | R41 |
| `check_lines.bats` | each new rule, with its breach |

F3 is proven by hand on the machine, as F1 is, and recorded. Q1 to Q5 and
Q8 are measured on the machine, three warm runs each, and
recorded in `docs/specs/shared-store/measurements.md`; Q8 with a real
`make build` in a scratch worktree, which also proves R45 on the real
packages.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Floor, Build host half, Gate, Test one, Audit, Smoke test |
| R2 | Floor |
| R3 | Build host half, Prune, Copy cleanup, Migration |
| R4 | Cleanup, every caller |
| R5 | Tests of each R4 script |
| R6 | Cleanup |
| R7 | Image builder |
| R8 | Copy cleanup |
| R9 | Build container half, Audit |
| R10 | Vendor folders, Build host half, Gate, Test one, Audit |
| R11 | Vendor folders, Store (`vendor`), Build host half; rule `store-writes` |
| R12 | Vendor folders, Store (`vendor`, `lock`) |
| R13 | Vendor folders, Store (`vendor`, `staged()`) |
| R14 | Build host half, Prune |
| R15 | Vendor folders |
| R16 | Store, Build container half, Build host half |
| R17 | Store (`key`) |
| R18 | Store (`key`) |
| R19 | Store (`key`, `build`), Build container half |
| R20 | Store (`entries`) |
| R21 | Build container half, Store |
| R22 | Build container half, Store (key files, fragments) |
| R23 | Build container half |
| R24 | Gate, Test one |
| R25 | Build container half, Gate, Test one, Audit |
| R26 | Store (`records`), Build container half |
| R27 | Test one, Build container half |
| R28 | Audit, Store (`records`) |
| R29 | Build container half, Build target half |
| R30 | Tree volume, Gate |
| R31 | Gate, Store |
| R32 | Gate, Copy cleanup |
| R33 | Store (`trim`, `size`) |
| R34 | Store (`trim`), Gate, Test one, Audit, Build host half |
| R35 | Store (`entries.use`, `records todo`) |
| R36 | Prune, Store (`vendor prune`) |
| R37 | Prune |
| R38 | Prune |
| R39 | Prune, Store (`size`) |
| R40 | Migration |
| R41 | README, `docs/README.md`, glossary |
| R42 | Build target half, Store (`build`) |
| R43 | Store (`key`, `build`), Build target half |
| R44 | Store (`build`, `lock`), Build target half |
| R45 | Build target half (stamps, fragments, `INSTALL_TO`) |
| R46 | Build target half, Store (`compile`, `link`) |
| R47 | Vendor folders, Build host half, Gate (`vendor_ready`, with `scripts/tidy-one`), Test one, Audit, Prune, Copy cleanup, Migration |
| R48 | Vendor folders (`--tidy-cache`), Store (top folders, `init`), Gate (with `scripts/tidy-one`), Prune, Copy cleanup, Migration |
| Q1 | Build container half; measurements |
| Q2 | Store, Build container half; measurements |
| Q3 | Gate, Tree volume; measurements |
| Q4 | Store; measurements |
| Q5 | Tree volume; measurements |
| Q8 | Store, Build target half; measurements |

## Boundary rules

Each is a `scripts/check-lines.sh` rule run by `scripts/check` over the
Makefile, `scripts/` and `tools/`, with its breach in `scripts/breaches/`:

- **`store-writes`:** outside `tools/store/`, no line spells `/store` but
  the `STORE` variables' definitions and `myfoss-os-store:/store` mounts,
  and no line runs `rm`, `mv`, `cp`, `ln`, `mkdir`, `touch`, `install` or
  a `>` redirection on `$(STORE)` or `${STORE}`.
- **`store-key-pure`:** `tools/store/key.py` imports only `hashlib`,
  `collections.abc`, `dataclasses` and `typing`.
- **`store-entry`:** outside `tools/store/`, nothing imports a module of
  `tools.store` but the package itself; the Makefile and scripts run it
  only as `python -m tools.store`.
- **`vendor-folder-name`** (it replaces `vendor-volume-name`): only
  `scripts/vendor-folders.sh` spells `volume-subpath=`, and only
  `scripts/migrate-store` spells `myfoss-os-vendor-`.
- **`cleanup-trap`:** only `scripts/cleanup.sh` runs `trap`, and
  `scripts/tidy-cached.sh`, which gate-speed-2's rule keeps from sourcing
  anything; the rule names it as its one exception.
- **`image-build-tag`:** only `scripts/build-image.sh` runs `docker build`
  with `--tag` or `-t`.
- Outside each component, code and the component's tests use only its
  entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-03 | Store | `notes` command and `--key-text` option added to the interface | The gate's coverage needs counters in the run's folder from the first unit built in the store (batch 3), and the audit's plugin key must reach the object's key |
| 2026-12-03 | Store | `records pass --key` and `records show` added to the interface | A coverage report is kept as a record under a key the Makefile forms, and one `show` call gives the gate each program's record and coverage file, so a run with nothing changed starts no process for each program (Q3) |
| 2026-12-03 | Approach, ADR 0006 (replaces 0004) | Vendor sources and clang-tidy's cache move into the store; fact F3 (Docker's `volume-subpath`) added | The user's change (05:07): one volume holds everything shared |
| 2026-12-03 | Vendor folders (was Vendor volumes), Store | `vendor-folders.sh` replaces `vendor-volumes.sh` (names, `--mounts`, `--old-prefix`); fill-vendor fills through `store vendor fill` into a stage, via `fetch-release.sh`'s `VENDOR_SRC`; Store gains the `vendor` module and commands, makes its top folders, and trims and sizes only entries | R10 to R13, R33, R36 as changed |
| 2026-12-03 | Build host half, Gate, Test one, Audit | Vendor mounts from `vendor-folders.sh --mounts`; fill-vendor before the first container that mounts them, in every gate mode; `tidy-cache/` by a Subpath mount | R47, R48 |
| 2026-12-03 | Prune, Copy cleanup, Migration | Prune removes vendor folders through `store vendor prune`; both mount `tidy-cache/`; Migration also lists the vendor volumes by pin and `myfoss-os-tidy-cache` | R8, R36, R40, R48 as changed |
| 2026-12-03 | Boundary types, Flows, State, Errors, Dependencies, Testing, Traceability, Boundary rules | Vendor folder and `tidy-cache/` types; the vendor flow; `vendor-folder-name` replaces `vendor-volume-name`; rows for R47 and R48 | Follow from the changes above |
| 2026-12-03 | Prune, Copy cleanup, Migration, Store | Prune's vendor step runs before its tidy step; Copy cleanup and Migration run the new `store init` first; neither tidy step runs with no store | architecture-reviewer 1 (round design-4b-1); spec-reviewer 2 (round spec-4b-1) |
| 2026-12-03 | Store, Boundary types, Flows, State | `entries.discard` renames into a fresh `trash/<unique>/` and deletes only that; trim and `vendor prune` both use it; trim removes day-old trash | architecture-reviewer 2 |
| 2026-12-03 | Prune, F3, State | The keep list is this checkout's `vendor-folders.sh` over each live worktree's package dirs plus the folders running containers mount (F3 (e)); unreadable pins remove none | architecture-reviewer 3; spec-reviewer 3 |
| 2026-12-03 | Gate, Audit, Flows, Build host half | `vendor_ready`, called by `dev_obj` as `image_ready` is, fills once a run, and `scripts/tidy-one` gets it; `trim-store` mounts only the store and needs no `vendor` | architecture-reviewer 4; spec-reviewer 1 and 4 |
| 2026-12-03 | Testing, Traceability | R11's test and row name `store-writes` | architecture-reviewer 5 |
| 2026-12-03 | Vendor folders, Migration, Boundary rules | `--old-prefix` goes, `myfoss-os-vendor-` lives in `migrate-store` alone; `--tidy-cache` prints `tidy-cache/`'s mount, so `vendor-folders.sh` alone spells `volume-subpath=`; Migration copies the old tidy cache in | architecture-reviewer 6 and 7; spec-reviewer 6 |
| 2026-12-03 | Build, target half | A library's key covers the digests of its Links and the toolchain's and libc++'s as inputs, not `--after` stamps, and a dynamic link's key covers the digests it needs through `--key-text`; only Bash, toybox and the sysroot use `--after` | Batch 6 and 7 built it so, as those digests are the files make already waits on; the design text said otherwise |
| 2026-12-03 | Store, Build host half, Gate, Test one, Audit, Prune | `store size` prints `store <y> GB of <cap> GB` (one decimal), `store trim` prints R33's lines only when it removed entries or is still over, and `make trim-store` runs both; the gate and test-one trim through `dev_obj`, which passes `SOLIBRE_STORE_CAP_GB` when set, and the audit through a container of its own; Prune's vendor container runs `vendor prune`, or `init` when the pins or the running mounts can't be read, then the tidy step, and ends with `size` | Details the batch 8 and 9 entries needed that the design left open |
| 2026-12-13 | Testing | Paths moved by source-layout. | source-layout R14. |
