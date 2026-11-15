# Design: parallel-checkouts

## Kind of software

Build and test tooling: shell scripts and the Makefile's host half, under
the rules for all software, scaled to scripts. The one pure rule, R2's
suffix, lives in one small script that every caller runs. Nothing under
`src/`, `tools/` or `vendor/` changes.

## Approach

One POSIX sh helper prints the suffix S, and the Makefile, the gate, the
audit and the smoke test's display framework each run it once and append
S to every Docker name they use. Two new POSIX sh scripts hold the logic
too long for a recipe: `seed-vendor.sh`, which fills a worktree's vendor
volumes from the main ones in one offline container, and
`prune-checkouts.sh`. The Makefile gains `stop`, `prune-checkouts` and
`JOBS`, and `qemu.sh` gains `--title`.

Alternatives considered:

- **Language of the new scripts:** POSIX sh, run as `sh scripts/<name>`,
  like `checkout-id.sh` and `fetch-release.sh`. The helper also runs in
  the container under bats, and `make build` and `make vendor` today need
  only make and Docker on the host. Not chosen: Bash, which would make
  every `make build` need Homebrew's Bash 4.4.
- **Where seeding decides:** one container per run, which reads the
  stamps and pins, copies and checks every package, and prints R14's
  lines. Not chosen: a container per package (21 container starts on
  every worktree build, even when nothing needs seeding); deciding on the
  host, which can't read the volumes without a container anyway.
- **Seeding's two halves:** one file with two entry points, the host's
  (`seed-vendor.sh <image> ...`) and the container's (`seed-vendor.sh
  --copy ...`), as `qemu.sh` and `vendortree` take a mode. The two share
  the mount layout, and the spec names one file. Not chosen: the
  container's half as a string in the host's script, which neither
  shellcheck nor a test can reach.
- **Who names the volumes seeding uses:** the Makefile passes each
  package with its main and own volume names, so the naming rule stays
  in the Makefile. Not chosen: the seeder working out names from S,
  which would add a copy of the vendor naming rule.
- **The R12 failure line for a container that never starts:** none. The
  seeder ignores the container's status, so `get.sh` then downloads.
- **`make stop`'s match:** an ERE built from the disk path by escaping
  every metacharacter, anchored to a `qemu-system-x86_64` first word.
  The recipe's own shell holds only the escaped text, so it can't match.
  Not chosen: the raw path as the pattern, whose `.` matches any
  character and which the recipe's own shell would match.
- **The prune logic:** a script of its own (`scripts/prune-checkouts.sh`)
  that tests can run with stub `docker` and `git`. Not chosen: a long
  recipe in the Makefile, which neither shellcheck nor a stub test can
  reach.

## Components

### Suffix helper: `scripts/checkout-suffix.sh`

- **Job:** R1 to R4, the only copy of R2's rule.
- **Depends on:** POSIX sh and POSIX `tr`, `cksum` and `cut` with
  `LC_ALL=C`, so BSD and GNU tools give the same output.
- **Interface:** `checkout-suffix.sh [path]` prints S and a newline, or
  nothing, and exits 0, or exits 2 with R4's usage line. It resolves the
  path with `cd` and `pwd -P`, takes `<name>` by parameter expansion and
  `tr`, and `<hash6>` as `printf '%06x'` of the CRC modulo 16777216. A
  failure to resolve exits non-zero with no output.

### Makefile host half

- **Job:** R5 to R8, R15, R16, the targets of R17, R20, R22 to R24.
- **Depends on:** the helper, `seed-vendor.sh`, `prune-checkouts.sh`,
  `qemu.sh`; GNU Make 3.81.
- **Interface:**
  - `CHECKOUT_SUFFIX`: outside `_` goals, `$(shell sh
    scripts/checkout-suffix.sh || echo !)`, and `$(error)` naming the
    helper when it holds `!` (Make 3.81 has no `.SHELLSTATUS`). Under
    `_` goals it is empty and the helper never runs. It is set before
    the container half, so `--warn-undefined-variables` stays quiet.
  - `vendor_volume = $(VOLPFX)-$(subst /,-,$(1))$(2)`, a package and a
    suffix, the only Makefile copy of the vendor naming rule.
    `VENDOR_VOLUMES`, `distclean` and seeding's list use it. `IMAGE` and
    one variable that holds the build objects volume's name, which the
    mount and `clean` both use, append `$(CHECKOUT_SUFFIX)`.
  - `vendor` runs `sh scripts/seed-vendor.sh $(IMAGE)` with, for each
    package, `<package dir> <main volume> <own volume>`, then `_vendor`.
  - `JOBS ?=`. `build` passes `-j$(or $(JOBS),"$$(nproc)")` to the
    container's make, so `make -n` shows `-j4` or the `nproc` form.
  - `run` and `run-direct` pass `$(CURDIR)/build/...` paths and
    `--title '<title>'`, the title `Solibre - <folder>` with each single
    quote escaped as `'\''`, each path in double quotes.
  - `stop` runs `pkill -f '^([^ ]*/)?qemu-system-x86_64 .*file=<path>,'`,
    where `<path>` is `$(CURDIR)/build/solibre.img` with each comma doubled,
    as qemu.sh writes it. `ere_quote` escapes each ERE metacharacter, and
    the single quotes are escaped both in its shell argument and in
    `STOP_DISK`. Status 1
    (no match) counts as success.
  - `clean` and `distclean` remove names that end in `$(CHECKOUT_SUFFIX)`,
    with a `-` on each `docker ... rm` line. `clean` removes the image
    only when the suffix is non-empty.
  - `DRY_RUN ?=`. `prune-checkouts` runs `DRY_RUN='$(DRY_RUN)' sh
    scripts/prune-checkouts.sh`.
  - `stop` and `prune-checkouts` are `.PHONY`.

### Gate: `scripts/check`

- **Job:** R5 to R7 and R25 for the gate.
- **Interface:** a `set_names` function sets `CHECKOUT_SUFFIX`, `IMAGE`
  and `OBJ_VOLUME` with `declare -gr`, replacing today's `readonly`
  constants. It takes the suffix from `sh scripts/checkout-suffix.sh` in
  a plain assignment to a local first, so `set -e` stops the gate if the
  helper fails. `main` calls it after its existing `cd`, which stays in
  `main`. Sourcing the file runs nothing, and a test calls `set_names` in
  its fake folder. `vendor_volumes` appends the suffix. The `tests` check passes `-j${JOBS}` to
  the container's command as an argument, never inside the script text,
  when `JOBS` is set and non-empty. The script falls back to
  `-j"$(nproc)"`.

### Audit: `scripts/audit`

- **Job:** R5 to R7 and R25 for the audit.
- **Interface:** names as in the gate, with `set_names` also setting
  `IMAGE_AMD64`. `JOBS`
  reaches each `make build` and the gate through the environment, so the
  audit has no code for it.

### Smoke display: `scripts/smoke-display.sh`

- **Job:** R5 and R6 for the smoke test.
- **Interface:** `SMOKE_IMAGE` is the environment's value when that is
  set and non-empty. Otherwise it is `myfoss-os-dev` followed by `sh
  scripts/checkout-suffix.sh`'s output in the current folder, which is
  the top of the checkout when `smoke-test.sh` runs.

### Seeder: `scripts/seed-vendor.sh`

- **Job:** R8 to R14.
- **Depends on:** the Docker CLI on the host. In the container, the
  image's Python and `tools.vendortree` from the repository, as
  `fetch-release.sh` runs it.
- **Interface:**
  - Host half: `seed-vendor.sh <image> [<package dir> <main volume> <own
    volume>]...`. A count of arguments that isn't one plus a multiple of
    three is a usage error (exit 2). It drops each package whose two names
    are equal, and exits 0 at once when none are left, with no `docker`
    call (R8). One `docker volume inspect --format '{{.Name}}'` of the
    remaining main volumes lists those that exist; its status is
    ignored. A volume it doesn't list is missing (R10). If any exist, it
    runs one container: `docker run --rm --network none -v "$PWD:/os:ro"
    -w /os`, each existing main volume at `/seed/<package dir>/main:ro`,
    each such package's own volume at `/seed/<package dir>/own`, then
    `<image> sh scripts/seed-vendor.sh --copy` with `<package dir> <main
    volume>` pairs. It exits 0 whatever the container's status (R12).
  - Container half: `seed-vendor.sh --copy [<package dir> <main
    volume>]...`, under `SEED_ROOT` (default `/seed`), with `PYTHON`
    (default `/opt/solibre-python/bin/python`). For each package in turn:
    skip it if `own/.get-version` exists (R9). The pin is the value of
    `<package dir>/get.sh`'s one line `VERSION=<literal>`, unquoted and
    of `[A-Za-z0-9._-]` only, a contract a boundary rule checks; a
    package without that line is skipped. Skip the package when `main/.get-version` is missing or
    differs from the pin. Otherwise print R14's line, empty `own` with
    `find -mindepth 1 -delete`, `cp -RPp` each top-level entry of `main`
    except the stamp, and run `vendortree check own`. Then copy the stamp
    only if `main`'s stamp still equals the pin. On any failure, empty
    `own` and print R14's failure line. Exit 0.

### Pruner: `scripts/prune-checkouts.sh`

- **Job:** R17 to R19.
- **Depends on:** `git`, the Docker CLI, the helper.
- **Interface:** `DRY_RUN=<any> prune-checkouts.sh`. It reads `git
  worktree list --porcelain`'s `worktree <path>` lines (R18 on failure)
  and gets the live suffix from the helper for each folder that exists (a
  gone one is skipped; a helper failure stops it, with R18's message). It lists `docker
  volume ls --format '{{.Name}}'` and `docker image ls --format
  '{{.Repository}}'` (R18 if either fails). It keeps the suffixed names
  (`^myfoss-os-.*-[0-9a-f]{6}$`) that end
  with no live suffix, sorted and without repeats. Then, volumes first,
  it prints each line of Interfaces and, unless `DRY_RUN` is non-empty,
  runs `docker volume rm` or `docker image rm` on that name, carrying on
  past a failure (R19).

### QEMU launcher: `scripts/qemu.sh`

- **Job:** R21.
- **Interface:** `boot` takes `--title <text>` and adds `-name guest=<text>`, with each comma of the text and of every
  `-drive file=` path doubled.
  The `(($# >= 2)) || usage` guard already makes a bare `--title` exit 2.
  `USAGE` and the header comment name the option.

### Tests: `tests/scripts/`

- **Job:** the acceptance of R1 to R25. Each file carries `Covers:
  parallel-checkouts R<n>`.
- **Interface:** new `checkout_suffix.bats`, `seed_vendor.bats`,
  `prune_checkouts.bats` and `make_targets.bats`. The last runs `make
  -n` in fake trees: the Makefile, the helper and two `vendor/*/*/get.sh`
  copied into a `mktemp -d` folder with a `.git` file or folder. Changed:
  `qemu_boot.bats`, `make_jobs.bats`, `check_lines.bats`, `audit.bats`,
  `check_cxx.bats` and `smoke_display.bats`. The fake repositories copy
  in the helper beside `checkout-id.sh`. Name assertions build the
  expected names from the helper's output for the folder, which under
  bats in a linked worktree is `/os` with a `.git` file. Tests that
  source the gate or the audit call `set_names` in their folder.
  `make_targets.bats` ties `make stop` to `qemu.sh`: it runs `qemu.sh`
  with the stub QEMU on `$(CURDIR)/build/solibre.img`, joins the
  recorded command with spaces as `pkill -f` sees it, and checks that
  the ERE `make -n stop` prints matches that line and not one built
  from another checkout's path.

### Docs

- **Job:** R26 and R27: the README section and targets table, and the
  Names forms with `$S` in `docs/specs/test-scaffolding/{spec,design}.md`
  and `docs/specs/filesystem-hierarchy/spec.md`, each with a change log
  row naming this task.

## Boundary types

- **Helper to callers:** S on stdout, empty for a main checkout. The
  exit status is non-zero on a failure, and every caller stops then.
- **Makefile to seeder:** the image name and `<package dir> <main
  volume> <own volume>` triples.
- **Seeder host to container:** the mounts at `/seed/<package
  dir>/{main,own}` and `<package dir> <main volume>` pairs. The
  container's stdout holds R14's lines and goes to make's output.
- **Pruner:** `git`'s porcelain `worktree` lines become paths, then live
  suffixes. Docker's name listings become orphan names, then the
  `volume <name>` and `image <name>` lines.
- **`JOBS`:** from the command line or the environment, into the
  Makefile, the gate and the audit's makes. It becomes `-j<n>` on the
  container's make, or `nproc` when it is empty.

## Flows

- **Any host make goal:** the helper runs once and the names take S
  (R5, R6). A container make with a `_` goal never runs it.
- **`make build` in a linked worktree:** `docker-image` builds
  `myfoss-os-dev$S`. `vendor` then seeds: equal names are dropped, the
  main volumes are inspected, and one offline container copies, checks
  and stamps each package whose pin matches (R8 to R12, R14). `_vendor`
  runs each `get.sh`, which finds a seeded package current (R13).
  `_compile` runs with `-j<JOBS>` (R24).
- **`make run` / `run-direct`:** absolute paths and the title to
  `qemu.sh`, which adds `-name` (R20 to R22). **`make stop`:** `pkill`
  on the escaped pattern (R23).
- **`make clean` / `distclean`:** remove this checkout's suffixed names
  (R15, R16). **`make prune-checkouts`:** list the worktrees, then the
  suffixes, then the orphans; print them and remove them unless it is a
  dry run (R17 to R19).
- **Gate and audit:** `main` changes to the top of the checkout, then
  `set_names` takes the names from the helper (R5 to R7). The
  gate's `tests` check takes `-j<JOBS>`, and the audit's makes take it
  from the environment (R25).

## State and concurrency

- Each checkout owns its suffixed image and volumes. Only its own
  Makefile, gate and audit write them. The main checkout keeps owning
  the main names. A linked worktree reads its main vendor volumes only
  through `docker volume inspect` and `:ro` mounts (Q3).
- Seeding reads main volumes that the main checkout's session may be
  rewriting at the same moment. `fetch-release.sh` empties the folder,
  extracts, then writes the record and the stamp last. So a copy taken
  mid-fetch fails `vendortree check`, or finds no stamp or a changed
  one, and is emptied (R12). The worktree's stamp is written only after
  the check passes. An interrupted seed leaves no stamp, and the next
  run empties the volume again (R9).
- One window of risk remains. If the main checkout removes a main volume
  (`make distclean`) between seeding's inspect and its `docker run`,
  Docker creates that volume again, empty, though it is mounted `:ro`.
  The window is under a second, and nothing in this task removes main
  volumes from a worktree.
- Docker's layer cache and the daemon's CPU and memory stay shared, with
  no locks (Scope). Two goals at once in one checkout are unsupported,
  as today.

## Errors

- **Helper:** exit 2 with the usage line; non-zero and no output when the
  path can't be resolved. The Makefile turns that into `$(error)`. The
  gate's and the audit's `set_names` and the smoke framework assign its
  output in a plain assignment under `set -e`, so they stop before any
  `docker` command.
- **Seeder:** a usage error exits 2 and fails `vendor`. Every other
  failure is per package: R14's failure line, an emptied volume, then a
  download (R12).
- **Pruner:** R18's messages, or each failed `rm`'s own stderr and exit
  1 at the end (R19).
- **`make stop`:** `pkill`'s status 1 becomes 0. Any other status fails
  the target.
- **`qemu.sh`:** a bare `--title` prints the usage and exits 2.

## Dependencies

No new third-party dependency. The new scripts use POSIX tools, the
Docker CLI, `git` and macOS's `pkill`, and the image's existing Python
runs `tools.vendortree`. The guides are the brief's: build/Make,
languages/SH (the three new scripts), languages/BASH (gate, audit,
`qemu.sh`, smoke framework, bats files) and tools/Docker. The
Dockerfile doesn't change.

## Testing

- **In the gate's shell tests:** each component's bats file (traceability
  table). The seeder's host half is tested with a stub `docker` that
  logs each call. The tests check: no call when every pair is equal; the
  inspect first; no `-v` of a main volume that the inspect doesn't list;
  every main `-v` ending `:ro`; `--network none`. The container half is
  tested by running it directly, with `SEED_ROOT` under `mktemp -d` and
  a stub `PYTHON` that records whether `own/.get-version` exists when
  `check` runs and can fail on request. The pruner uses stub `docker` and
  `git`, including a name with a live suffix, a main name, a gone
  worktree's names, `DRY_RUN=0`, a failing `git` and a failing `rm`.
- **Known answers for R2:** at least one case at a fixed path under
  `/tmp` whose `<hash6>` is written into the test. It is computed once by
  hand on the macOS host and in the container, and both must agree,
  which shows the Constraints' BSD and GNU equality.
- **To confirm while building** (no spike):
  - `docker volume inspect --format '{{.Name}}'` with several names
    prints the existing ones and exits non-zero when one is missing.
  - macOS `pkill -f` matches QEMU's arguments joined by spaces, starting
    with `qemu-system-x86_64`.
  - Cocoa's title shows `QEMU Solibre - config-server`.
- **By hand, end to end:**
  - Q2: `make smoke-test` with `JOBS=4`.
  - Q3: the logging `docker` shim over `make build`, `scripts/check` and
    `make smoke-test`, with the log grepped for main names.
  - Q4: `make build`'s output shows R14's lines and no `fetching` line.
  - Q5: the window title, and `make stop` with a second checkout's QEMU
    left running.
  - R3: a symbolic link to the worktree on the macOS host.
- **Q1:** the gate on every commit, and the audit once at the end.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Suffix helper, Tests (`checkout_suffix.bats`) |
| R2 | Suffix helper, Tests (`checkout_suffix.bats`, known answers) |
| R3 | Suffix helper, Tests (`checkout_suffix.bats`), by hand on macOS |
| R4 | Suffix helper, Tests (`checkout_suffix.bats`) |
| R5 | Makefile host half, Gate, Audit, Smoke display, Seeder |
| R6 | Makefile host half, Gate, Audit, Smoke display, Tests (`check_lines.bats`) |
| R7 | Makefile host half, Gate, Audit, Tests (`make_targets.bats`, `check_cxx.bats`, `audit.bats`) |
| R8 | Makefile host half (`vendor`), Seeder, Tests (`seed_vendor.bats`) |
| R9 | Seeder, Tests (`seed_vendor.bats`) |
| R10 | Seeder, Tests (`seed_vendor.bats`) |
| R11 | Seeder, Tests (`seed_vendor.bats`, `check_lines.bats` `VERSION=` contract) |
| R12 | Seeder, Tests (`seed_vendor.bats`) |
| R13 | Seeder (stamp and record copied), by hand (Q4) |
| R14 | Seeder, Tests (`seed_vendor.bats`) |
| R15 | Makefile host half (`clean`), Tests (`make_targets.bats`) |
| R16 | Makefile host half (`distclean`, `vendor_volume`), Tests (`make_targets.bats`) |
| R17 | Pruner, Makefile host half (`prune-checkouts`), Tests (`prune_checkouts.bats`, `check_lines.bats` main names) |
| R18 | Pruner, Tests (`prune_checkouts.bats`) |
| R19 | Pruner, Tests (`prune_checkouts.bats`) |
| R20 | Makefile host half (`run`, `run-direct`), Tests (`make_targets.bats`) |
| R21 | QEMU launcher, Tests (`qemu_boot.bats`) |
| R22 | Makefile host half, Tests (`make_targets.bats`) |
| R23 | Makefile host half (`stop`, `ere_quote`), QEMU launcher (the `file=` argument), Tests (`make_targets.bats`, with `qemu.sh`) |
| R24 | Makefile host half (`JOBS`), Tests (`make_jobs.bats`) |
| R25 | Gate, Audit, Tests (`make_jobs.bats`, `check_cxx.bats`, `audit.bats`) |
| R26 | Docs (README) |
| R27 | Docs (earlier specs and design) |
| Q1 | All |
| Q2 | Smoke display, Makefile host half |
| Q3 | All the names, Seeder (`:ro`, inspect first), by hand |
| Q4 | Seeder, Makefile host half (`vendor`), by hand |
| Q5 | Makefile host half (`run`, `stop`), QEMU launcher, by hand |

## Boundary rules

Each rule is a `check_lines.bats` case, which the gate's `shell tests`
run:

- Only `scripts/checkout-suffix.sh` works out S. No `cksum` appears in
  the Makefile, `scripts/check`, `scripts/audit`,
  `scripts/smoke-display.sh`, `scripts/seed-vendor.sh` or
  `scripts/prune-checkouts.sh` (R6).
- Every Names value in the Makefile, the gate, the audit and the smoke
  framework carries the helper's output. This is R6's acceptance case,
  which replaces the VOLPFX case and keeps its check, still covering
  console-shell R8: the Makefile's `VOLPFX` equals the gate's and the
  audit's `VOLPFX`, the prefix of `SMOKE_IMAGE`'s default and the prefix
  in `prune-checkouts.sh`'s pattern.
- No main name is a suffixed name (R17): a case builds every main name,
  the fixed ones and one vendor volume per `vendor/*/*/get.sh`, and
  checks that none matches `prune-checkouts.sh`'s pattern.
- Every `vendor/*/*/get.sh` has exactly one line starting `VERSION=`,
  and it matches `^VERSION=[A-Za-z0-9._-]+$`: the seeder's contract
  (R11).
- The Makefile runs `checkout-suffix.sh` only above the `ifneq ($(filter
  _%,$(MAKECMDGOALS)),)` line, so the container half never runs it.
- Under `scripts/`, only `prune-checkouts.sh` runs `docker volume rm`
  or `docker image rm` (or `rmi`). Among the other files, only the
  Makefile's `clean` and `distclean` do. So seeding, the gate, the audit
  and the smoke test never remove a volume or an image (Q3).
- `seed-vendor.sh` never runs `docker volume create`, and
  `seed_vendor.bats` checks that its every main-volume mount is `:ro`
  (R10, R11).

## Order of work

The first gated commit must already hold the helper and its use in the
Makefile, the gate, the audit and `smoke-display.sh`. Until then, the
only thing run is bats, with `docker run` on the existing image.

1. **Names and seeding (R1 to R14).** The helper and its tests. The
   names in the four files, with the updated `audit.bats`,
   `check_cxx.bats`, `smoke_display.bats` and the `check_lines.bats`
   cases. The seeder and `vendor`. Then check that Docker has about 10
   GB free and run `JOBS=4 make vendor`. The gate's C++ checks need this
   worktree's vendor volumes, and seeding fills them without a download.
   Run the gate after that. The spec and design go into this commit.
2. **Job count (R24, R25).**
3. **QEMU (R20 to R23).**
4. **Cleanup (R15 to R19).**
5. **Docs (R26, R27).**

After these, run the audit and the by-hand checks for Q2 to Q5, each with
`JOBS=4`, one at a time.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-14 | Seeder | The copy is `cp -RPp`, as `fetch-release.sh` copies, not `cp -a`. | spec-reviewer 5 (rebuild-1): the design now describes the code. |
| 2026-11-14 | Pruner, Seeder, Makefile, qemu.sh | The pruner skips only a folder that is gone and stops on a helper failure; the seeder's copy status comes from find and a failed package never ends the others; `make run` quotes its paths; qemu.sh doubles commas. | rebuild-1 review findings. |
| 2026-11-15 | Makefile, Pruner, qemu.sh | The design text now matches the code: quoted title and paths, doubled commas in `-name` and every `-drive file=`, the pruner's skip and stop rules. | spec-reviewer 5 (rebuild-2). |
