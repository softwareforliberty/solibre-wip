# Spec: shared-store

## Summary

The disk filled (926 GB) with copies: each checkout's work volume held 37
to 86 GB, mostly three trees of test objects and programs (`tests/gate`
20 GB, `tests/gate-cov` 17 GB, `tests/one-<id>` 17 GB, in
`myfoss-os-build-obj-desktop-environment-307b33` on 2026-12-02), where
`tests/gate`'s 7,443 objects had only 878 distinct contents (`worker.o`:
131 copies, 4 distinct); and every checkout kept its own 22 vendor volumes,
about 4.3 GB. This task keeps each built thing once, by what it's built
from, in one store every checkout shares, the OS's own builds as well as
the tests'; keeps vendor sources once per
pin; isolates a run only where its writes must not reach anyone else;
refuses to start a build when the disk is nearly full; caps the store; and
makes every script remove what it made, on every way it can end. The
developers, the commit gate, the audit and vibes' throwaway worktrees use
the result. Everything shared lives in one Docker volume, the store: its
entries, the vendor sources and clang-tidy's cache.

## Scope

**In scope:** the Makefile; `scripts/check`, `scripts/audit`,
`scripts/test-one`, `scripts/tidy-one`, `scripts/smoke-test.sh`,
`scripts/prune-checkouts.sh`,
`scripts/check-cleanup`, `scripts/scan-dev-image`, `scripts/step-times.sh`,
`scripts/fetch-release.sh`, `scripts/mkdisk.sh`,
`scripts/install-if-changed.sh`, `scripts/check-lines.sh`,
`scripts/gate-folder.sh`;
retiring `scripts/seed-vendor.sh`; new scripts and a new Python tool for the
store, the floor, the cleanup, the vendor folders, the image builds and the
migration; where clang-tidy's cache lives (R48); the target builds of vendor packages and the objects and
programs of our bundles, which `make build` and the audit make (R42 to
R46); their tests; `README.md`, `docs/README.md`, `GLOSSARY.md`.

**Out of scope:** what our bundles assemble from those builds (the
bundle folders, the edition, the disk image's staging), which stays in
each work volume; what the clang-tidy cache holds and how its owners keep
it (shared-tidy-cache); what any test checks; vibes' own scripts (its gate,
rules-bite, check-all and worktree removal), whose gaps the Notes of the
designer's report list for the user.

### Survey: what is made per checkout or per run at the base

Sizes are those measured on 2026-12-02; "not measured" ones are measured
read-only by the first entry of the rebuild plan and written here.

| Thing | Made by | Holds | Size | Why it exists | In the new layout |
| --- | --- | --- | --- | --- | --- |
| Volume `myfoss-os-build-obj$S` | Makefile, check, audit, test-one | every build tree of the checkout | 37 to 86 GB | isolation (the checkout's own sources) and speed (incremental builds) | kept as the work volume, without objects, programs, native builds or target builds (R16, R25, R42, R46) |
| `tests/gate` (main: `gate-<id>`) | the gate | per-program objects, programs, markers, counters | 20 GB | speed | key files, links and header lists only (R25) |
| `tests/gate-cov` | the gate | the C++ programs built with `--coverage` | 17 GB | another flag set | as `tests/gate` (R25) |
| `tests/one-<id>` | test-one | the gate's programs again | 17 GB | isolation from the gate's markers and counters | gone: test-one builds in the gate folder; counters go to the run's folder (R23, R25) |
| `tests/mull-<id>`, `mull-passed-<id>` | the audit | Mull builds and their pass records | none on this Docker (0 B) | another flag set; clones sharing a volume | `tests/mull` of links; pass records in the store (R25, R28) |
| `mull-report-<id>` | the audit | the last Mull report | none on this Docker (0 B) | passing a report between two containers | the audit's run volume (R4) |
| `tests/references`, `tests/fuzz-seeds` | `make update-references`, `update-fuzz-seeds` | the gate's programs again | 1.4 GB and 82 MB | isolation from pruning | gone: the gate folder (R25) |
| `references-new`, `fuzz-seeds-new` | the same | the run's output | 37 MB and 0.5 MB (left by an earlier run) | scratch | removed at the end (R9) |
| Native build folders (`libcxx-native`, `freetype-native`, `harfbuzz-native`, `libunibreak-native`, `sheenbidi-native`, `sandbox-native`) | the gate, test-one | build trees and prefixes | 41 MB (libc++ 27 MB) | speed | store entries; build trees removed (R16, R19) |
| Target builds of vendor packages (`kernel`, `kernel-headers`, `musl`, `toolchain`, `libcxx`, `bash`, `toybox`, the libraries, fonts, …) | `make build`, the audit | each package built from its pin | 1.2 GB (the kernel 1.1 GB) | speed | store entries, one per package and key, holding its outputs; build trees removed; a link and a key file per package (R42 to R45) |
| Builds of our bundles (`init`, `sandbox*`, `udev`, `kdl`, `display*`, `toolkit`, `desktop`, `files`, …) and the fuzz harnesses (`fuzz`) | `make build`, the audit | the checkout's own sources built | 28 MB (the fuzz harnesses 13 MB) | isolation: the sources differ | objects and programs are store entries; key files and links only (R46) |
| What our bundles assemble (`bundles`, `edition`, `boot`, `include`, `protogen`, `settings`, `digests`, `stamps`, flags files) | `make build` | installed copies, staging and generated files | 92 MB | results | kept per work volume |
| Vendor volumes `myfoss-os-vendor-<group>-<pkg>$S`, 22 | `make vendor`, `seed-vendor.sh` | sources at the pin | about 4.3 GB a checkout | isolation | one vendor folder per pin in the store, shared (R10) |
| Volume `myfoss-os-ccache` | check, test-one | compiled test objects | 5.3 GB | speed | retired: the store replaces it (R24) |
| Volume `myfoss-os-tidy-cache` | check | clean clang-tidy keys | 33 MB | speed | the store's `tidy-cache/` (R48) |
| Images `myfoss-os-dev$S`, `myfoss-os-dev-amd64$S` | make, check, audit, test-one | tags of shared layers | layers only; a replaced image stays, untagged | isolation (each checkout's Dockerfile) | tags kept; a replaced image removed (R7) |
| Container `myfoss-os-gate$S` | check | the gate's long-lived container | its writable layer | speed (gate-speed R8) | kept; each command's scratch removed (R4) |
| Containers `myfoss-os-<tool>-…-p<pid>$S` | every script and make target | one run's work | none after `--rm` | isolation | removed by their starter on every exit (R4) |
| Host temporary files (check's background folder, audit's results, log, backup and parts, step-times' output, scan-dev-image's results, prune's scratch, the smoke test's scratch and disk clones) | those scripts | scratch | small; disk clones are APFS clones | scratch | removed on every exit (R4) |
| Container temporary folders (`TESTDIR`, `mktemp` in recipes, fetch-release's download, mkdisk's staging, tidy-cached's text) | recipes and scripts in containers | scratch | inside the container | scratch | removed with the container (R4) |
| `build/coverage/shell-parts`, `mutants/` | the audit | kcov's parts, mutmut's copies | none now (0 B) | scratch | removed after use (R9) |
| `build/` results (`bzImage`, `initramfs.cpio`, `solibre.img`, `edk2-vars.fd`, `docs/`, `coverage/shell`, `sbom.cdx.json`), `build/cppcheck`, `build/grype-db`, `build/gate-copy-sources` | make, check, audit, scan-dev-image | results and small caches | 683 MB (`solibre.img` 640 MB) | results; speed | kept |
| vibes' gate copy `$TMPDIR/vibes-gate-*` | vibes' gate | a worktree of what's staged | the repository's files | isolation | vibes removes it; it builds on its checkout's work volume through a tree volume (R30) |
| rules-bite copies `$TMPDIR/rules-bite-*` | vibes' rules-bite | a worktree, its own image tag and work volume | a cold work volume | isolation | as before, now without vendor or test-object copies (R32) |
| check-all and audit worktrees | vibes | a worktree with its own image tag, work volume and seeded vendor volumes | a full work volume | isolation | the shared store; check-cleanup removes the rest (R8) |
| Our own sources | git | the checkout's files | the repository | the checkout itself | nothing to share: git already shares the history between worktrees |
| Docker's build cache | `docker build` | layers | 44 GB, 19 GB reclaimable | speed | kept, never pruned |

## Definitions

- **Store:** the Docker volume `myfoss-os-store` that every checkout and
  throwaway copy shares (see the glossary). It holds **entries**:
  objects, programs, native builds, target builds and records, each under
  its **key**, a SHA-256 of everything that makes it differ from another.
  It also holds the vendor folders (R10) and `tidy-cache/` (R48), which
  are not entries.
- **Compiler identity:** the compiler's `--version` output and the SHA-256
  of the executable it resolves to.
- **Unit:** one source compiled for one kind of test program (such as
  `worker-core`), with that kind's flags.
- **Native build:** the native (host-architecture) build of libc++,
  FreeType, HarfBuzz, libunibreak or SheenBidi, or the sandbox's native
  archive, which the test programs link.
- **Target build:** see the glossary. The packages are those `make build`
  and the audit build today: the kernel, its headers, musl, the
  toolchain's sysroot, Bash, toybox, libc++, the vendored libraries,
  xkeyboard-config and the fonts.
- **Tool identity:** the Compiler identity of any tool, such as `make`,
  CMake, Meson or a linker.
- **Work volume:** a checkout's `myfoss-os-build-obj$S`, as before.
- **Vendor folder:** see the glossary.
- **Subpath mount:** the docker argument `--mount
  type=volume,src=myfoss-os-store,dst=<path>,volume-subpath=<folder>`,
  with `,readonly` when read-only, which mounts one folder of the store at
  `<path>`.
- **Run volume:** a Docker volume one run of a script makes for itself.
- **Tree volume:** a gate copy's view of its checkout's work volume, which
  reads through to it and keeps the copy's writes in the copy's run volume.
- **Throwaway thing:** a host temporary file or folder, a container, a run
  volume, a tree volume, a stage folder in the store, or a folder one run
  makes for itself in a work volume.
- **Every exit path:** success, failure, and the signals INT, TERM and HUP.
- **Use:** a run uses an entry when it builds it, finds it, or builds, runs
  or skips a program made from it.
- **Refusal:** the line `disk floor: <n> GB free on <place>, under the
  floor of <m> GB; free some with make prune-checkouts or make
  trim-store, or set SOLIBRE_DISK_FLOOR_GB` on stderr, exit status 1, and
  no container started; `<n>` is rounded down, `<place>` is `the host
  disk` or `Docker's disk`.

## Requirements

### Disk floor

- **R1:** `scripts/check`, `scripts/audit`, `scripts/test-one`,
  `scripts/smoke-test.sh` and every make target that starts a container
  give the Refusal before anything else when the free space on the host
  disk holding the checkout, or on Docker's disk, is under the floor.
  Docker's disk is measured when the build image already exists.
- **R2:** The floor is 60 GB. `SOLIBRE_DISK_FLOOR_GB`, in the environment
  or as a make variable, sets it in whole GB, and `0` turns the check off.
  Any other value prints `disk floor: SOLIBRE_DISK_FLOOR_GB must be a
  whole number of GB, not '<value>'` on stderr and exits 2.
- **R3:** `make clean`, `distclean`, `stop`, `prune-checkouts` and
  `trim-store`, `scripts/check-cleanup` and `scripts/migrate-store` never
  check the floor, so space can always be freed.

### We always clean up

- **R4:** Every throwaway thing is removed by the script that starts the
  process that makes it, on every exit path, before that script exits. The
  scripts are `check`, `audit`, `test-one`, `smoke-test.sh`,
  `prune-checkouts.sh`, `scan-dev-image`, `fill-vendor.sh`,
  `disk-floor.sh`, `tree-volume.sh`, `migrate-store`, and the shell of
  every make recipe that starts a container. A temporary folder inside a container goes with the container.
  A command in the gate's long-lived container removes its own scratch
  folder on every exit path.
- **R5:** Each script R4 names has bats tests that run it to success, to
  failure, and interrupted by INT and by TERM, and find nothing left of the
  throwaway things it made. A script that starts its run with another's
  function, as `scripts/scan-dev-image` does with the audit's, is covered
  by the tests of that function and of the script's use of it.
  Now: mutation-scope R36.
- **R6:** A script ends with its own status after cleaning up: its result,
  or 130 after INT, 143 after TERM, 129 after HUP. A removal that fails
  prints `cleanup: could not remove <what>` on stderr and changes no
  status.
- **R7:** Building an image tag removes the image the tag named before,
  when no tag and no container uses it any more. Docker's build cache is
  never pruned.
- **R8:** `scripts/check-cleanup` in a throwaway copy removes the copy's
  containers, run volumes, tree volumes, work volume and image, by its
  suffix, as before, and never the store or another checkout's names.
- **R9:** `make update-references` and `make update-fuzz-seeds` remove
  `references-new` and `fuzz-seeds-new` when they end, on every exit
  path. The audit removes `build/coverage/shell-parts` once it has merged
  them and `mutants/` once it has scored them.

### Vendor sources by version, and the tidy cache

- **R10:** Each vendor package's sources at one pin are one vendor folder,
  `vendor/<pkg>@<VERSION>-<hash>/` in the store, where `<pkg>` is the last
  part of the package's folder (such as `org.kernel.linux`), `<VERSION>`
  the `VERSION=` line of its `get.sh`, and `<hash>` the first 12 hex
  digits of the SHA-256 of that `get.sh`. Every checkout whose `get.sh` is
  the same uses the same folder, mounted read-only by a Subpath mount at
  `/os/<package dir>/src`, where the sources are mounted today.
- **R11:** A vendor folder is filled once: `make vendor` fills each folder
  of the checkout's pins that the store lacks, in a stage, and puts it in
  place by one rename, as R20 says for entries; nothing writes in it after.
  A container mounts a vendor folder at its sources' path only read-only,
  and nothing but the store's own tool writes under the store's `vendor/`.
  In a checkout whose vendor
  folders are all in the store, `make vendor` downloads and writes nothing
  and starts no container with a network.
- **R12:** Two `make vendor` runs filling the same vendor folder at once
  both succeed: one fills it while the other waits, then finds it in the
  store. The folder then passes `tools.vendortree check`.
- **R13:** A fill that stops before the end leaves no vendor folder, and
  the next `make vendor` fills it from empty.
- **R14:** `make distclean` removes what `make clean` removes and never the
  store; `make prune-checkouts` removes a vendor folder once no live
  checkout pins it (R36).
- **R15:** `scripts/seed-vendor.sh` and its test are removed, as no
  checkout has vendor sources of its own to seed.
- **R47:** A container that mounts vendor folders starts only after the
  run has filled the checkout's pins as `make vendor` does: every make
  target that runs one depends on `vendor`, and the gate (in any mode),
  `scripts/test-one`, `scripts/tidy-one` and the audit fill once, before
  their first such container, and not at all in a run that starts none.
  With every folder in the store, this starts one container, with no
  network. The containers of `make trim-store`, `make prune-checkouts`,
  `scripts/check-cleanup` and `scripts/migrate-store` mount no vendor
  folder, and these never fill or depend on `vendor`.
- **R48:** clang-tidy's cache is the store's folder `tidy-cache/`, mounted
  writable by a Subpath mount at `/tidy-cache` wherever the gate,
  `scripts/tidy-one`, `scripts/check-cleanup` and `make prune-checkouts`
  mounted `myfoss-os-tidy-cache`, which nothing mounts any more. This
  replaces these parts of shared-tidy-cache, whose other requirements hold
  unchanged:
  - its Shared cache is `tidy-cache/`, and its R1's mount the one above;
  - its R4 and R5: with no store volume, `scripts/check-cleanup` and `make
    prune-checkouts` leave the cache alone, printing nothing about it;
    with a store that lacks `tidy-cache/`, they make it and go on;
  - its R7: `myfoss-os-tidy-cache` is a name of the base's layout, which
    prune reports as unknown (R37) until `scripts/migrate-store` removes
    it (R40);
  - its R8: the README as R41 says.

### The store

- **R16:** Every test object, test program, native build and test record
  is an entry in the store; a work volume holds no copy of one.
- **R17:** An object's key covers the preprocessed source (so the source,
  every header it includes, and every macro), every compiler argument but
  the output names and the preprocessor's own (`-I`, `-isystem`, `-iquote`,
  `-D`, `-U`, `-include`), the contents of each `--config` file, the
  working folder, and the compiler identity. Equal keys share one entry;
  any other difference makes another. Acceptance: `worker.cc` compiled for
  a sanitized kind, an unsanitized kind and the coverage build gives three
  entries; one source compiled the same way for two kinds gives one.
- **R18:** A program's key covers its objects' keys in link order, every
  link argument but the output name, the key or content of each library
  it names, the compiler identity, and the Tool identity of a linker it
  names (`--ld-path`).
- **R19:** A native build's key covers its package's `get.sh`, its
  `build.mk`, its settings file, the compiler identity, and the keys of the
  native builds it builds on; the sandbox's archive's covers its sources
  and flags instead of a pin.
- **R20:** An entry is written once: built in a stage folder of its own,
  then put in place by one rename, and never changed after. A reader finds
  the whole entry or none. Two runs building the same key at once both
  succeed and leave one entry.
- **R21:** A make run compiles each unit at most once, and only when the
  store lacks its key. Acceptance: building every test program in a new
  work volume, after another checkout built the same tree, compiles
  nothing.
- **R22:** A unit is built again when its source, a header its last build
  read, its kind's flags, or its entry (gone from the store) changed; a
  program, when one of its units' keys or its link inputs changed, or its
  entry went. A run with nothing changed builds nothing. The other
  behaviours of test-scaffolding R30 and R31 hold.
- **R23:** A test program's coverage counters are written in the run's
  own folder, never in the store or a work volume, and gcovr reads them
  there.
- **R24:** Nothing uses ccache or mounts `myfoss-os-ccache` any more.

### One test tree

- **R25:** A checkout's test tree is its gate folder
  (`scripts/gate-folder.sh`), and its C++ coverage build is
  `<gate folder>-cov`; both hold only key files, links and header lists.
  The gate, `scripts/test-one`, `make update-references` and `make
  update-fuzz-seeds` build in them, and the audit's Mull builds in
  `build/obj/tests/mull`. No other folder is under `build/obj/tests/`.
- **R26:** A program that passes leaves a record keyed by its entry's key,
  the test data's sum and the build image's id, with its coverage file,
  and a run skips a program with such a record, unless `TEST_ALL` is set,
  in any checkout; building the same image content again gives the same id,
  so the image is built without a provenance attestation (gate-speed R4 otherwise as before). A coverage report
  that passes is kept under the key of its programs' coverage records,
  `gcovr.cfg` and gcovr's version, and printed again instead of made again.
  Now: lint-test-caches R8, R10, R12.
- **R27:** `scripts/test-one` reads and writes no records, and runs every
  program it is given, as gate-speed R9 says.
- **R28:** The audit's Mull pass records are store records, under the key
  the audit forms today.
  Now: gate-speed-3 R12.
- **R29:** A run in a work volume of the base's layout removes everything
  under `build/obj/tests/` that R25 doesn't name, and `mull-passed-*`,
  `mull-report-*`, `references-new`, `fuzz-seeds-new` and the native
  build, target build and object folders R16, R42 and R46 replace.

### Target builds and our bundles

- **R42:** Every target build is one entry in the store, holding the
  package's outputs (its install tree, or the files its build makes, such
  as the kernel's `bzImage` and `gen_init_cpio`), never its build tree. A
  work volume holds no copy of one, only the files installed from it into
  `build/obj/bundles/`, and `build/`'s results.
- **R43:** A target build's key covers its package's `get.sh` (the pin),
  its `build.mk` and settings file, each config file it reads (such as
  `config/kernel.config` and toybox's `config`), the text of its build
  command and each script that command runs, the Tool identity of each
  compiler, linker and build tool it runs, and the keys of the target
  builds it builds on (Bash and toybox on musl, the sysroot on musl and
  the kernel headers, each library on the sysroot, libc++ and its Links).
- **R44:** A make run uses a target build whose key is in the store and
  builds nothing for it, in any checkout. Otherwise it builds the package
  from an empty build tree in a stage and publishes it as R20 says, so a
  change of the kernel's config builds the whole kernel. A run needing a
  key another run is building waits for it and builds nothing. A failed
  build publishes nothing and fails the run with the build's output.
- **R45:** A target build is built again only when an input of its key
  changed or its entry left the store; what is built from it is built
  again only when its content changed (bundle files and `build/`'s
  results keep their times, as before). Acceptance: in a second work
  volume, `make build` on a tree another checkout built builds no
  package; a changed pin or config file builds that package and those
  built on it, and no other; an entry removed from the store builds that
  package alone.
- **R46:** Every object, program, shared library and archive of our
  bundles, and each of the audit's fuzz harnesses, is an entry in the
  store, keyed and built as R17, R18 and R20 to R22 say for test objects;
  an archive's key is a program's, with `ar`'s Tool identity for the
  linker's. A make run with nothing changed compiles and links nothing.

### Throwaway copies

- **R30:** A gate copy (`VIBES_GATE_CHECKOUT` set) builds on its
  checkout's work volume without changing it: its runs read the checkout's
  work volume through a tree volume, whose writes go to the copy's run
  volume, and `scripts/check` removes both at the end. Acceptance: after a
  gate run on staged content that differs from the checkout's, the
  checkout's work volume has the same files, contents and times as before.
- **R31:** A gate copy's new entries go to the store and stay.
- **R32:** A throwaway copy without `VIBES_GATE_CHECKOUT`, such as
  rules-bite's, builds in a work volume of its own, as before, which
  `scripts/check-cleanup` removes.

### Store cap

- **R33:** The store's cap is 50 GB, and `SOLIBRE_STORE_CAP_GB` sets it
  in whole GB (any other value prints `store: SOLIBRE_STORE_CAP_GB must be a whole
  number of GB, not '<value>'` on stderr and exits 2).
  Trimming a store over 90% of its cap removes entries in order of last
  use, oldest first, until the store is at most 80% of the cap
  (store-trim-interval R3), never an entry used in the last hour, and prints `store: trimmed <n> entries, <x> GB;
  <y> GB of <cap> GB`. A store still over its cap after that prints
  `store: <y> GB is over the cap of <cap> GB in entries used in the last
  hour; raise SOLIBRE_STORE_CAP_GB` on stderr; neither fails the run.
  A trim that finds another running prints neither line.
  The cap, the sizes these lines and R39's print, and trimming count only
  entries, never the vendor folders or `tidy-cache/`.
  Now: gate-speed-3 R33, R34. Since 2026-12-15 the default cap is 120 GB,
  and a mutation run's trim keeps every entry used since the run began
  (`trim --keep-since`), so a whole-tree run keeps its builds (gate-speed-3
  follow-up 8). Since 2026-12-16 it is 250 GB: at 120 GB the linked test
  programs alone (94 GB) kept the store at its cap, so each gate's trim
  removed what another checkout's gate had built an hour before, and that
  gate recompiled for up to 40 min only to find every program had passed
  before (W36).
- **R34:** Trimming runs at the end of the gate's `tests` check, of
  `scripts/test-one`'s programs, and of the audit's `c mutation tests`,
  and when `make trim-store` runs it. A trim started while another runs
  does nothing. A run whose tree names an entry that was trimmed builds
  that entry again rather than failing.
- **R35:** Every run marks each entry it uses as used then, and a run
  uses every entry its goals depend on, even when it builds nothing: a
  build's target builds, native builds and bundle objects, and a test
  run's native builds, as well as the programs and objects it runs or
  skips. A run in which `make` finds everything up to date marks them by
  one store command over the stamps and key files of its work folder,
  which marks no key that no entry has. Since 2026-12-15 a run first
  removes each key file and stamp of its work folder whose entry a trim
  has removed (`store forget`), so `make` builds the entry again rather
  than a link failing on it; it reads the folder only when a trim has
  removed entries since it last did (W33). Since 2026-12-16 it also reads
  it when it last did over ten minutes ago, as a checkout on older code
  trims without touching `trimmed`, and a link that meets a key file whose
  entry is gone removes that file and says to run `make` again (W35).

### Prune

- **R36:** `make prune-checkouts`, as well as what it removes today, removes
  each vendor folder that no live checkout pins and no running container
  mounts, printing `vendor <folder>` (such as `vendor
  org.kernel.linux@6.1.2-0123456789ab`), and each run volume and tree
  volume whose process isn't running, printing `volume <name>`; `DRY_RUN`
  works as before. A vendor folder is removed under the same lock a fill
  of it takes (R12), so a fill and its removal never overlap. When a live
  checkout's pins can't be read, such as from a `get.sh` with no
  `VERSION=` line, it removes no vendor folder, prints `prune-checkouts:
  cannot read the pins of <path>, so no vendor folder is removed` on
  stderr, does the rest, and exits 1 at the end. The same when the
  running containers' mounts can't be listed, with `prune-checkouts:
  cannot list the running containers' mounts, so no vendor folder is
  removed`. When this checkout has no image `myfoss-os-dev<suffix>` it
  prints `prune-checkouts: no image myfoss-os-dev<suffix>, so no vendor
  folder is removed` and `prune-checkouts: no image myfoss-os-dev<suffix>,
  so the shared clang-tidy cache is left as it is` on stderr, removes
  neither, and exits 0.
- **R37:** It prints `prune-checkouts: unknown <kind> <name>` on stderr for
  each volume, image or container named `myfoss-os-…` that is none of the
  names in Interfaces, sorted, and removes none of them.
- **R38:** It prints `prune-checkouts: throwaway worktree left: <path>` on
  stderr for each live worktree whose folder name starts `vibes-gate-` or
  `rules-bite-`, and removes none.
- **R39:** It ends with `store <y> GB of <cap> GB`, unless the store
  volume doesn't exist or this checkout has no image (R36), when it
  prints no such line.

### Migration and documents

- **R40:** `scripts/migrate-store` prints `<kind> <name> <size>` for each
  name of the base's layout on this Docker, then `total <size>`: this
  checkout's vendor volumes, other checkouts' vendor volumes,
  `myfoss-os-ccache` and `myfoss-os-tidy-cache`, and the vendor volumes by
  pin this task made before R10 moved them into the store
  (`myfoss-os-vendor-<group>-<pkg>-<VERSION>-<hash>`, with no suffix).
  With no option it removes nothing; `--remove` removes this checkout's
  and the vendor volumes by pin; `--remove --other-checkouts` also removes
  the rest. Each removal prints `removed <kind> <name>`. Before it removes
  `myfoss-os-tidy-cache`, it copies each of its files that `tidy-cache/`
  lacks into `tidy-cache/`.
- **R41:** The README's "Several checkouts at once" says the new names,
  the store with its vendor folders and `tidy-cache/`, the floor, the cap
  and how to trim and migrate, and drops
  seeding and ccache; its "The commit gate" says clang-tidy's records are
  in the store's `tidy-cache/`; its "Building and running" says the test
  programs' objects are in the store, and its `make distclean` row says
  what R14 says; `docs/README.md` lists this spec and ADR 0006, with 0004
  marked superseded by 0006; the glossary has the store's terms.

## Interfaces

**Names on Docker** (`$S` the checkout's suffix):

| Name | What |
| --- | --- |
| `myfoss-os-store` | the store: its entries, `vendor/<pkg>@<VERSION>-<hash>/` (R10) and `tidy-cache/` (R48) |
| `myfoss-os-build-obj$S` | a work volume |
| `myfoss-os-run-<tool>-p<pid>$S` | a run volume |
| `myfoss-os-tree-<tool>-p<pid>$S` | a tree volume |
| `myfoss-os-dev$S`, `myfoss-os-dev-amd64$S` | the images, as before |
| `myfoss-os-gate$S`, `myfoss-os-<tool>-<purpose>-<detail>-p<pid>$S` | the containers, as before |

**Settings:** `SOLIBRE_DISK_FLOOR_GB` (R2), `SOLIBRE_STORE_CAP_GB` (R33),
both whole GB, read from the environment or as make variables.

**Commands:** `make trim-store` trims the store now (R33) and prints its
line. `scripts/migrate-store [--remove [--other-checkouts]]` (R40); any
other argument prints `usage: scripts/migrate-store [--remove
[--other-checkouts]]` and exits 2.

**Messages:** the Refusal; R2's, R6's, R33's, R36's, R37's, R38's, R39's
and R40's lines. Every other script keeps its output as it is where a test
matches it.

## Quality requirements

- **Q1:** After `scripts/check --all`, `build/obj/tests/` in the work
  volume holds at most 100 MB.
- **Q2:** A new worktree's first `scripts/check`, on a tree that another
  checkout has passed, compiles no test object and builds no native build.
- **Q3:** A gate run with nothing changed takes at most 10% longer than at
  the base, `7eeeb30f` (median of three warm runs, in a gate copy).
- **Q4:** After `scripts/check --all`, the store's object entries number no
  more than the distinct units of that run, and a second checkout's
  `scripts/check --all` on the same tree adds no entry.
- **Q5:** A gate copy's run volume holds at most 50 MB when its run ends,
  for a commit that changes one test source.
- **Q8:** A new worktree's first `make build`, on a tree another checkout
  has built, builds no target build and compiles no object.

## Constraints

- Vendor sources are never changed; the project adapts through build
  config and shims in `src/`.
- Docker's build cache is never pruned.
- The commit gate passes at every commit of this task.
- Docker Desktop on macOS, with Docker 29.9.3 here, whose `volume-subpath`
  makes the Subpath mount and refuses to start a container whose folder is
  missing (Docker's `--mount` documentation; proven by hand as design F3);
  GNU Make 3.81 on the host and 4.3 in the image.
- POSIX sh for scripts that run in containers or are sourced by sh scripts;
  Bash for `check`, `audit`, `test-one`, `check-cleanup`, `scan-dev-image`
  and `migrate-store`; Python 3, as `tools/` is checked, for the store's
  tool.
- Old-layout names belonging to other checkouts are removed only with the
  user's approval, through `scripts/migrate-store --other-checkouts`.

## Assumptions

- The host disk is the file system holding the checkout, measured with
  `df -Pk`; Docker's disk is the file system of a container's root.
- A pass record holds for any checkout: the same program, test data and
  image pass the same way. A new image runs every program once more.
- Dropping the preprocessor's arguments from an object's key is safe: the
  preprocessed text holds their whole effect.
- A run marks entries used when it starts using them, so a trim never
  removes an entry a run started with in the last hour.
- The old per-checkout test trees, native and target build folders and
  object folders in other checkouts' work volumes are removed by R29 when
  each checkout first runs on this layout; migrate-store deals only in
  whole volumes.
- Every container mounts the checkout at `/os` and the store at `/store`,
  so a path a target build records, such as musl-gcc's prefix or a
  library's runpath, is the same in every checkout.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-03 | Summary, Scope, Survey, Definitions | The store also holds the vendor folders and `tidy-cache/`; Vendor volume becomes Vendor folder; Subpath mount defined; where the tidy cache lives comes into scope | The user's change (05:07): one volume, `myfoss-os-store`, holds everything shared |
| 2026-12-03 | R10, R11, R12, R13, R14, R15 | Vendor sources move from one volume per pin to a folder per pin in the store, filled in a stage and put in place by a rename, mounted read-only by a Subpath mount; sealed now means present in the store | The user's change; reworks what batch 2 built |
| 2026-12-03 | R47 | Added: a run fills the checkout's pins before any container mounts vendor folders | Docker won't start a container whose subpath folder is missing (ADR 0006) |
| 2026-12-03 | R48 | Added: clang-tidy's cache moves from `myfoss-os-tidy-cache` to the store's `tidy-cache/` | The user's change; overrides only where shared-tidy-cache R1 put the cache |
| 2026-12-03 | R8, R33, R36, R39, R40, R41, Interfaces, Constraints, Assumptions | check-cleanup keeps the store whole; the cap counts and trims only entries; prune removes vendor folders under their lock, printing `vendor <folder>`; migrate-store lists `myfoss-os-tidy-cache` and the vendor volumes by pin; the names table loses both kinds of volume; Docker 29.9.3's `volume-subpath`; the tidy cache starts empty | Follow from R10 and R48; the user said the cap trims only entries and `tools/store` removes old vendor folders under its lock |
| 2026-12-03 | Scope, R47, R48 | `scripts/tidy-one` fills and mounts `tidy-cache/` like the gate; a run fills only when it starts a container that mounts vendor folders; trim-store, prune, check-cleanup and migrate-store mount no vendor folder and never fill | spec-reviewer 1 and 4 (round spec-4b-1): tidy-one mounts both through the gate's `dev_obj`, and Docker refuses a missing Subpath folder (design F3) |
| 2026-12-03 | R48 | Names the parts of shared-tidy-cache it replaces: the Shared cache and R1's mount, R4 and R5 with no store or no `tidy-cache/`, R7 (the old volume reported as unknown until migrated), R8 | spec-reviewer 2, project-docs-reviewer 1 |
| 2026-12-03 | R36 | A vendor folder a running container mounts is kept; an example of `vendor <folder>`; unreadable pins remove no folder, with a line and exit 1 | spec-reviewer 3 and 7, architecture-reviewer 3 |
| 2026-12-03 | R11 | Says vendor folders are mounted only read-only at their sources' path and written only by the store's tool, as the store's mount at `/store` exposes them | architecture-reviewer 5 (round design-4b-1) |
| 2026-12-03 | R40, Assumptions | migrate-store copies `myfoss-os-tidy-cache`'s files into `tidy-cache/` before removing it; the assumption that `tidy-cache/` starts empty goes | spec-reviewer 6: the user said the volume moves in |
| 2026-12-03 | R41 | The README's commit-gate paragraph, "Building and running" and the `distclean` row; `docs/README.md` lists ADR 0006 and marks 0004 superseded | project-docs-reviewer 2 and 3 |
| 2026-12-03 | Constraints | Cites Docker's documentation and design F3 for `volume-subpath` | spec-reviewer 5 |
| 2026-12-03 | R5, R33, R35, R36, R39 | R5 counts a script that starts with another's function as covered by that function's tests; R33 spells out the cap's refusal line and says a skipped trim prints nothing; R35 says a run marks every entry its goals depend on, even when it builds nothing, by one command over the work folder; R36 and R39 describe the cases of no image and unlistable mounts | spec-reviewer (round rebuild-1) 3, 4, 5, 6, 7 |
| 2026-12-03 | R26 | The build image is built with `--provenance=false`, so the same content gives the same id | spec-reviewer Q3: each build's new id missed every record |
| 2026-12-10 | R28 | Gains `Now: gate-speed-3 R12.` (the mutation pass key covers the program's recorded inputs). | gate-speed-3 R26. |
| 2026-12-11 | R33 | Gains `Now: gate-speed-3 R33, R34.` (the size-based trim never removes a pass record, whose expiry after 14 days unused is a trim of its own, and the over-cap line names pass records). | gate-speed-3 R26. |
| 2026-12-13 | R5 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R26 | Each gains a `Now:` line naming lint-test-caches. | lint-test-caches R24. |
