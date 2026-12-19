# Spec: parallel-checkouts

## Summary

Every Docker resource the build, the gate and the audit use is named with
the fixed prefix `myfoss-os`, so checkouts of the repository working at the
same time clobber each other's build objects, retag each other's dev image
and wipe each other's vendor sources, and every `make run` window is a
"QEMU" whose process can't be told from another checkout's. This task gives
each linked git worktree its own names, derived by one helper from its
path, while the main checkout keeps today's names exactly. A worktree
copies its vendor sources from the main checkout's volumes instead of
downloading them when the pins match. New make targets stop this
checkout's QEMU and remove the resources of worktrees that no longer
exist, and a `JOBS` knob caps the build's parallelism. The developers and
agents that run `make`, `scripts/check` and `scripts/audit` in several
checkouts at once use the result.

## Scope

**In scope:**

- New `scripts/checkout-suffix.sh`, `scripts/seed-vendor.sh` and
  `scripts/prune-checkouts.sh`, the
  Makefile's host half, `scripts/check`, `scripts/audit`,
  `scripts/smoke-display.sh`, `scripts/qemu.sh`, their tests under
  `tests/scripts/`, the README, and the names in
  `docs/specs/test-scaffolding/{spec,design}.md` and
  `docs/specs/filesystem-hierarchy/spec.md`.

**Out of scope:**

- Isolating Docker's layer cache or the daemon's CPU and memory, and any
  lock between checkouts.
- Checkouts of branches without this change: they keep using the main
  checkout's names.
- `scripts/checkout-id.sh` and the per-checkout test folders it names in
  the build-objects volume (test-scaffolding R30, R32): unchanged.
- The smoke test's container name (`solibre-smoke-$$`), scratch folders
  and FIFOs; the Dockerfile's `org.opencontainers.image.title` label.
- Parallelism other than `make -j`: the gate's `BATS_JOBS` and
  clang-tidy's `xargs -P`.
- Anything under `src/`, `tools/` or `vendor/*/*/src`.

## Definitions

- **Gate:** `scripts/check`. **Audit:** `scripts/audit`.
- **Main checkout:** a checkout whose `.git` is a folder, or a folder with
  no `.git`. **Linked worktree:** a folder whose `.git` is a file.
- **Resolved path:** a folder's path with every symbolic link resolved, as
  `pwd -P` prints it inside the folder.
- **Suffix (S):** what `checkout-suffix.sh` prints for a checkout (R1, R2),
  without its newline: empty for the main checkout.
- **Names:** the Docker names of a checkout, by resource:

  | Resource | Name |
  | --- | --- |
  | Dev image | `myfoss-os-dev$S` |
  | amd64 image (audit) | `myfoss-os-dev-amd64$S` |
  | Build objects volume | `myfoss-os-build-obj$S` |
  | Vendor sources volume, one per package | `myfoss-os-vendor-<group>-<pkg>$S` |

  `<group>/<pkg>` is the package's folder under `vendor/`, such as
  `libraries/org.libc.musl`. **Main names** are these with an empty S.
- **Stamp:** the file `.get-version` at the root of a vendor volume, which
  `fetch-release.sh` writes holding the version it fetched.
- **Pinned version:** the `VERSION` that this checkout's `get.sh` for the
  package sets.
- **Live suffix:** the suffix `checkout-suffix.sh` prints for a path that
  `git worktree list --porcelain` lists. A listed worktree whose folder is
  gone has no `.git`, so it has no live suffix.
- **Suffixed name:** a volume name or image repository that starts
  `myfoss-os-` and whose last `-`-separated part is six lowercase hex
  digits. No main name is one. **Orphaned:** a suffixed name that ends with
  no live suffix.

## Requirements

### Checkout suffix

- **R1:** `scripts/checkout-suffix.sh [path]` (path defaults to `.`)
  prints nothing and exits 0 when the path is a folder and its `.git` is a
  folder or doesn't exist. A path that can't be resolved (it doesn't exist,
  or isn't a folder) prints nothing on stdout and exits non-zero (R4).
- **R2:** When `<path>/.git` is a file, it prints `-<name>-<hash6>` and a
  newline, and exits 0. `<name>` is the last component of the resolved
  path, lowercased, with each run of characters outside `[a-z0-9]`
  replaced by one `-`, then cut to its first 20 characters. `<hash6>` is
  the CRC that `cksum` prints for the resolved path followed by a newline,
  modulo 2^24, as six lowercase hex digits with leading zeros. Acceptance:
  folders named `Config Server.v2`, `a_very_long_worktree_name_2026` and
  `--Feature--` give `<name>` `config-server-v2`, `a-very-long-worktree`
  and `-feature-`.
- **R3:** One resolved path gives the same output on every run, including
  when given through a symbolic link to it; two folders with the same name
  under different parents give different `<hash6>`.
- **R4:** Given more than one argument, it prints `usage:
  checkout-suffix.sh [path]` to stderr and exits 2. A path that can't be
  resolved makes it exit non-zero with nothing on stdout, and every caller
  stops then.

Acceptance for R1 to R4: `tests/scripts/checkout_suffix.bats` shows each
case.
Now: mutation-scope R36.

### Names

- **R5:** Every Docker image and volume that the Makefile, the gate, the
  audit and the smoke test build, run, mount or remove is named as in
  Names, with S of the checkout they run in, except the main vendor
  volumes that seeding inspects and mounts read-only (R10, R11); in the
  main checkout every name is exactly today's.
- **R6:** The Makefile (`IMAGE`, `OBJ_VOLUME`, `VENDOR_VOLUMES`), the gate
  (`IMAGE`, `OBJ_VOLUME`, `vendor_volumes`), the audit (`IMAGE`,
  `IMAGE_AMD64`, `OBJ_VOLUME`, `vendor_volumes`) and
  `scripts/smoke-display.sh` (`SMOKE_IMAGE`) each get S from
  `scripts/checkout-suffix.sh`, and none repeats R2's rule.
  `SMOKE_IMAGE` is the environment's value when that is set and
  non-empty, otherwise `myfoss-os-dev` followed by the helper's S for the
  current folder. The Makefile runs the helper only when no goal starts
  with `_`, so the make runs that the host targets start in the container
  never run it. Acceptance: a test in
  `tests/scripts/check_lines.bats` replaces "the audit's volume prefix is
  the Makefile's VOLPFX" and checks that each of the four files calls
  `checkout-suffix.sh` and appends its output to every Names value it
  uses.
  Now: mutation-scope R36.
- **R7:** In a fake linked worktree the Makefile's `make -n` output, the
  gate's and the audit's docker arguments carry S in every name; in a fake
  main checkout they carry none.

### Vendor seeding

- **R8:** The Makefile's `vendor` target runs `scripts/seed-vendor.sh` on
  the host before `_vendor`. In the main checkout it runs no `docker`
  command.
- **R9:** In a linked worktree it does R10 to R12 for each package, in
  turn. It skips a package whose own vendor volume already exists and
  holds a stamp. A worktree volume without a stamp is never trusted: it
  is emptied before any copy into it.
- **R10:** It skips a package whose main vendor volume doesn't exist,
  finding out with `docker volume inspect`. No command it runs creates,
  mounts writable or changes any volume with a main name.
- **R11:** Otherwise, when the main volume's stamp equals the pinned
  version, it prints the R14 line, copies the main volume's whole content
  but the stamp into the emptied worktree's volume, keeping modes, times
  and symbolic links, then checks the copy with
  `python -m tools.vendortree check` as the audit's `vendor pristine`
  check does. Only when the check passes does it copy the stamp, last, so
  an interrupted seed leaves a volume without a stamp. The copy and check
  run in a
  container with `--network none`, where every main volume is mounted
  read-only (`:ro`). When the stamps differ, or the main volume has none,
  it copies nothing.
- **R12:** When the copy or the check fails, as when the main checkout was
  fetching that package during the copy, it empties the worktree's volume
  and prints the R14 failure line. A package that isn't seeded never fails
  the `vendor` target: `get.sh` then downloads it as usual.
- **R13:** A seeded package's `get.sh` downloads nothing: it prints
  `<name> <version> already present`, as `fetch-release.sh` does for a
  current package.
- **R14:** Seeding prints, for each copy, `seeding <package dir> <version>
  from <main volume>`, and for a failed one `seeding <package dir> failed;
  it will be downloaded`. `<package dir>` is such as
  `vendor/libraries/org.libc.musl`.

Acceptance for R8 to R12 and R14: tests with a stubbed `docker` show the
copy when the stamps match, with the stamp written after the check; no
copy when they differ or the main volume is missing; a worktree volume
without a stamp emptied and seeded again; the volume emptied when the
check fails; and no `docker` call in the main checkout. Acceptance for
R13: Q4.

### Cleanup

- **R15:** `make clean` removes `build/` and the volume
  `myfoss-os-build-obj$S`, and in a linked worktree also the image
  `myfoss-os-dev$S`. A volume or image that doesn't exist or can't be
  removed doesn't fail it.
- **R16:** `make distclean` does what `make clean` does, then removes the
  vendor volume `myfoss-os-vendor-<group>-<pkg>$S` of each package in
  this checkout, as R15 for errors. In a linked worktree it removes no
  volume with a main name.
- **R17:** `make prune-checkouts` prints each orphaned volume and image
  (Interfaces) and removes it, and removes nothing else: no live suffix's
  names and no name that isn't suffixed. With `DRY_RUN` set to any
  non-empty value, such as `1` or `0`, it prints the same lines and
  removes nothing. With no orphans it prints nothing and exits 0.
- **R18:** When `git worktree list --porcelain` fails, or
  `checkout-suffix.sh` fails for a listed folder that exists, `prune-checkouts`
  prints `prune-checkouts: cannot list the worktrees` to stderr, and when
  listing Docker's volumes or images fails, `prune-checkouts: cannot list
  the Docker names`; either way it removes nothing and exits non-zero.
- **R19:** When removing a name fails, as for a volume in use, it goes on
  with the others and exits non-zero at the end.

Acceptance for R15 and R16: `make -n clean` and `make -n distclean` in a
fake linked worktree and a fake main checkout show the names removed.
Acceptance for R17 to R19: tests with stubbed `docker` and `git`.

### QEMU

- **R20:** `make run` and `make run-direct` pass `scripts/qemu.sh` every
  file under `build/` as an absolute path, `$(CURDIR)/build/<file>`: the
  disk, the UEFI variable store, the kernel and the initramfs, each as one
  word, so a path with a space works.
- **R21:** `scripts/qemu.sh uefi|direct` takes `--title <text>` and then
  passes QEMU `-name guest=<text>` with each comma of the text doubled, so
  QEMU reads the text as given; without it, no `-name`. The paths of the disk, the UEFI variable store
  and the firmware code in `-drive file=` have their commas doubled too. `--title` with no
  value is a usage error (exit 2), and the usage line names it.
- **R22:** `make run` and `make run-direct` pass `--title "Solibre -
  <folder>"`, with an ASCII hyphen-minus as the separator, `<folder>`
  being the last component of `$(CURDIR)`, as it is.
- **R23:** `make stop` ends, with `pkill -f`, every QEMU process whose
  command line contains `file=$(CURDIR)/build/solibre.img,` (with each
  comma of the path doubled, as qemu.sh writes it), matched
  literally rather than as a pattern: this checkout's `make run` and
  `make run-direct` QEMU, and no other process, including another
  checkout's or a smoke test's QEMU and `make stop`'s own processes. With
  none running it exits 0.

Acceptance for R20 to R23: `qemu_boot.bats` with a stubbed
`qemu-system-x86_64` shows `-name <text>` only with `--title`, and the
usage error; `make -n run`, `make -n run-direct` and `make -n stop` show
the absolute paths, the title and the pattern.
Now: mutation-scope R36.

### Job count

- **R24:** The Makefile's host half takes `JOBS`, from the command line or
  the environment. Each host target that runs the container's make with
  `-j` (today `build`) passes `-j<JOBS>`; with `JOBS` unset or empty, the
  container's processor count (`nproc`), as today.
  Now: memory-budget R1 (no more jobs than the free memory holds).
- **R25:** The gate's `tests` check runs `make -j<JOBS> _test`, and every
  `make build` the audit runs builds with `JOBS` jobs; unset or empty, as
  today.
  Now: memory-budget R1.

Acceptance for R24 and R25: `make_jobs.bats` shows `-j4` with `JOBS=4`
and `nproc` without it; stubbed-docker runs of the gate and the audit
show `-j4` with `JOBS=4`.
Now: mutation-scope R36.

### Docs

- **R26:** The README has a section on working in several checkouts at
  once. It gives the Names and S; says what is still shared (Docker's
  layer cache, the daemon's CPU and memory); explains seeding; describes
  `make stop`, `clean`, `distclean` and `prune-checkouts` (`DRY_RUN=1`),
  warning that `prune-checkouts` treats the suffixed names of another
  clone's worktrees on the same Docker as orphaned; recommends a lower `JOBS` when several checkouts build at once; gives the
  disk each worktree needs (about 3.8 GB of vendor sources and 4.8 GB of
  build objects); and warns that several kernel builds or 2 GB QEMU
  guests at once can exhaust Docker Desktop's memory. Its targets table
  gains `make stop` and `make prune-checkouts` rows, and its `make clean`
  row says a worktree's image goes too.
- **R27:** `docs/specs/test-scaffolding/spec.md` and
  `docs/specs/filesystem-hierarchy/spec.md` give each volume and image by
  its Names form with `$S`. `docs/specs/test-scaffolding/design.md`'s
  `TEST_OBJ` entry names the volume `myfoss-os-build-obj$S` and says the
  checkouts sharing it are those with the same S. Each file gets a change
  log row naming this task.

## Interfaces

```text
scripts/checkout-suffix.sh [path]        prints S (R1, R2); exit 2 on usage
scripts/qemu.sh uefi|direct <disk> ... [--title <text>]
make stop
make prune-checkouts [DRY_RUN=1]          runs scripts/prune-checkouts.sh; errors (R18) to stderr
make <target> JOBS=<n>                    also JOBS=<n> scripts/check|audit
```

`make prune-checkouts` prints one line per orphan, volumes first, then
images, each sorted by name:

```text
volume <name>
image <name>
```

Seeding's lines (R14) go to stdout among `make vendor`'s output.

## Quality requirements

- **Q1:** `scripts/check` passes on every commit of the task, and
  `scripts/audit` passes.
- **Q2:** `make smoke-test` passes in a linked worktree.
- **Q3:** In a linked worktree, nothing writes a main name's resource.
  Acceptance: with a `docker` shim first on `PATH` that logs each command
  line and runs the real `docker`, `make build`, `scripts/check` and
  `make smoke-test` log no main name except seeding's
  `docker volume inspect` of the main vendor volumes, its container's
  `:ro` mounts of them, and the same names as arguments to
  `seed-vendor.sh --copy` on that container's command line.
- **Q4:** In a linked worktree whose main checkout has built, `make build`
  creates the worktree's suffixed image and volumes, and every vendor
  package whose pin matches is seeded (R14's line) and not downloaded
  (no `fetching` line).
- **Q5:** In this worktree, `make run` opens a window titled
  `QEMU Solibre - config-server`, and `make stop` closes that window and
  no other.

## Constraints

- The Makefile's host half runs under GNU Make 3.81 on macOS. The helper
  runs on the macOS host with BSD tools and, under bats, in the container
  with GNU tools, and gives the same output with both. Bash scripts need
  Bash 4.4 or later; POSIX sh scripts stay POSIX sh.
- The gate builds and tags the dev image, so the first commit that runs
  the gate must already hold the helper and its use in the Makefile, the
  gate, the audit and `scripts/smoke-display.sh`; until then nothing in a
  linked worktree may run `make`, `docker build` or the gate.
- Tests that assert names (`audit.bats`, `check_cxx.bats`,
  `smoke_display.bats`) and the job count (`make_jobs.bats`, for
  console-shell Q1 and gui-toolchain Q1) change to the new forms and keep
  their purpose: only the top make in the container takes `-j`.
- Tests carry `Covers: parallel-checkouts R<n>` markers. Every new or
  changed file passes the gate's linters.
- Vendor sources are never modified.

## Assumptions

- `<hash6>` hashes the path with its newline, as `scripts/checkout-id.sh`
  does with `pwd -P | cksum`, and keeps the CRC's low 24 bits. Not chosen:
  the CRC's first six printed digits, whose length varies.
- `<name>` keeps a leading or trailing `-` (`--feature--<hash6>`): the
  names stay valid Docker names, and the plan gives no stripping.
- A suffixed name is recognised by its six-hex-digit last part, which no
  main name has, so `prune-checkouts` can tell names of any worktree,
  live or gone, from main names.
- `prune-checkouts` knows only this repository's worktrees, so it treats
  every suffixed name of another clone's worktrees on the same Docker as
  orphaned and removes it (R26 warns of this).
- The plan doesn't give a failed copy (R12), `prune-checkouts`' output
  form, an unreadable worktree list or Docker listing, or a failed removal
  (R17 to R19), or
  `make stop` with nothing running (R23); each takes the outcome that
  removes or stops the least.
- QEMU's Cocoa display shows the `-name` text after its own `QEMU ` in the
  title, and garbles non-ASCII text such as `·`; QEMU isn't changed, so
  R22's title is ASCII and Q5 holds with that prefix.
- `JOBS` isn't validated: a value make rejects fails the build as make
  reports it.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-14 | R1, R4 | R1 covers an existing folder only; a path that can't be resolved prints nothing and exits non-zero, which R4 now says. | spec-reviewer 1 (rebuild-1): the code and the callers' `set -e` stops rely on the failure. |
| 2026-11-14 | Q3 | The acceptance also allows the main names as arguments to `seed-vendor.sh --copy`. | spec-reviewer 4 (rebuild-1): the seeding line passes them, and only R14's line uses them. |
| 2026-11-14 | R20, R21, R22, R23 | The paths are quoted words; `-name` is `guest=<text>` with doubled commas, and the disk's commas are doubled in `-drive` and in `make stop`'s pattern. | bug-reviewer 2 and 3, security-reviewer 3 (rebuild-1): a folder with a space or a comma broke `make run`. |
| 2026-11-15 | R18, R21 | R18 also covers a helper failure for a listed folder that exists; R21 doubles the commas of the variable store's and the firmware code's paths in `-drive` as well as the disk's. | spec-reviewer 2 and 4, bug-reviewer 1 (rebuild-2): `make run` still broke on a comma in the path, through the variable store. |
| 2026-12-05 | R5, R6, R15, R16, R17 | R5's suffix-free names in the main checkout and R6's names with S are replaced by two-instances R2 and R42; R15 and R16 by R30; R17's orphaned volumes and images by R31; its out-of-scope line keeping `scripts/checkout-id.sh` and its test folders unchanged by R44 (its Assumption's `<hash6>` still hashes the path as `checkout-suffix.sh` does). | two-instances R43. |
| 2026-12-13 | R1–R4, R6, R20–R25 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-19 | R24, R25 | Each gains `Now: memory-budget R1.` (with `JOBS` unset, the job count is the processors or what the free memory holds, whichever is less) | memory-budget R4 |
