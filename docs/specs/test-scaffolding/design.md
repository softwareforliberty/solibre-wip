# Design: test-scaffolding

## Kind of software

Test and build tooling, under the rules for all software scaled to
scripts, with one part in the OS components structure: the order tests
drive the init's steps through the fake `sys/` edges, as the step tests
in `docs/specs/filesystem-hierarchy/design.md` (the old design) do. No
file under `src/`, `tools/` or `vendor/` changes.

## Approach

The fakes gain one event log that every recorded action appends to, and
the two step test files gain run-order cases that compare it whole. The
gate's three line rules move into `scripts/check-lines.sh`, which greps
one file at a time so an unreadable file is never a pass. The pathgen
test wraps the real `render_make` in a spy. The audit gains two checks
that run in the build image: kcov over the gate's bats files, and Mull
over each C test program, built through a new Makefile target with
Clang and a per-program Mull config, run one mutant at a time with a
fixed timeout and scored by `scripts/mull_score.py` from Mull's report,
less the listed equivalent mutants. New C cases bring each program to the
bar. `scratch.h` registers an `atexit` removal of the scratch tree when
it makes the tree, and `test_files.c` tests it.

Alternatives considered, each an unattended decision:

- **Where the order tests live:** in `test_early_boot_steps.c` and
  `test_edition_init_steps.c`, so R18 scores their kills against the
  step sources. Not chosen: a new `steps/test_step_order.c`, which R18
  maps to no source, so Mull would ignore what it kills.
- **Reading files in `check-lines.sh`:** one `grep` per file, so each
  file's status is its own. Not chosen: one `grep` over every file,
  whose exit status mixes a match with an error differently in BSD and
  GNU `grep`.
- **Cleanup trigger:** `scratch_enter` registers it with `atexit`, so a
  `return` from `main` and every `exit` after the tree exists run it, and
  no `main` changes. Not chosen: a call at the end of each `main`, which
  misses the `exit` paths (R23).
- **Removal walk:** `openat`, `fdopendir`, `fstatat` and `unlinkat`
  (POSIX 2008, which the sys tests' `-D_DEFAULT_SOURCE` exposes). Not
  chosen: `nftw`, which needs `_XOPEN_SOURCE` that the unchanged test
  recipes don't define; `system("rm -rf")`, which flawfinder rejects.
- **`TEST_CC` unset:** `_c-test-programs` uses `gcc`, so the target has
  one set of rules. Not chosen: falling back to the four existing recipes,
  which builds the same programs two ways.
- **kcov:** a `kcov` build stage from the pinned v43 release tarball,
  checked against its SHA-256, as `gotools` builds from pinned tags. Not
  chosen: Ubuntu's package, which 24.04 lacks on both architectures.
- **Scoring Mull's results (R19, R28):** `mull-runner` runs with a
  threshold of 0 and writes its Elements (JSON) report, and
  `scripts/mull_score.py` computes the score less the exclusions. Not
  chosen: `mull-runner`'s own threshold, which can't leave out a
  mutant without a `// mull-ignore-next` comment in `src/`; the scorer
  inline in the audit, which the gate's Python checks never see and a
  test reaches only by sourcing the audit.
- **Repeatable results (R29):** one worker and a fixed per-run timeout,
  far above a test program's normal run, so neither load nor timing
  decides a mutant. Not chosen: a tolerance band around 80%.
- **Where the scratch cleanup's tests live:** in `sys/test_files.c`,
  which already uses `scratch.h`. Not chosen: a new
  `sys/test_scratch.c`, which `test_sources` would map to a
  `sys/scratch.c` that doesn't exist.

## Components

### Fake edges: `src/commands/org.solibre.init/tests/fakes/`

- **Job:** record the event order (R1 to R4) without changing what
  `said`, `calls` and `message` hold (Q2).
- **Depends on:** the `sys/` headers, as now.
- **Interface:** `struct fake` gains `char events[4096]`, one line per
  event, appended in the order they happen:
  - a console line: `say <text>`;
  - `files_read`: `read <path>`, recorded on entry, failing or not;
  - `files_names`: `list <path>`, recorded on entry;
  - every call `record` writes to `calls`: the same text.
  `fake_reset` clears it. An append that doesn't fit sets a new
  `bool events_full`, which `fake_reset` clears and each order test
  `CHECK`s is false, so a truncated log never passes. No fake gains or
  loses a symbol; R27's cases may add `struct fake` fields that script a
  result, cleared by `fake_reset`.

### Step order tests: `src/commands/org.solibre.init/tests/steps/`

- **Job:** R1 and R2 in `test_early_boot_steps.c`, R3 and R4 in
  `test_edition_init_steps.c`, each one case, so R5 holds.
- **Depends on:** `boot_run` or `session_run`, the fakes, `check.h`.
- **Interface:** each file gains a `fresh_run()` that calls `fresh()` and
  then empties the edition id (and for boot, both devices), and a wrapper
  that `fake_boot_fails` runs, calling `boot_run(&boot)` or
  `session_run(&session)`. Each case compares `fake.events` with the
  whole expected log, built from `paths.h` macros and the existing
  `mount_line` helper, then checks `fake.message` and `fake.finished`.
  Their `Covers:` lines add `test-scaffolding R1, R2, R5` and
  `test-scaffolding R3, R4, R5`.

### Mutant-killing cases: the C test programs

- **Job:** R27 and R28's list.
- **Interface:** each program the check fails gains cases in its own
  `test_<name>.c`, one behaviour each, in the file's style, starting from
  the spike's killing cases, until its score reaches 80%; the order cases
  above count towards the two step programs. A survivor goes in
  `src/commands/org.solibre.init/tests/equivalent-mutants.txt` only on one of R28's
  grounds, its reason naming the ground, which a reviewer checks against
  the source; any other survivor stays counted. The list starts with a
  comment giving its line form and R28's grounds.

### Line rules: `scripts/check-lines.sh`

- **Job:** R8 to R11, as in the spec's Interfaces.
- **Depends on:** Bash 4.4 and `grep -E`, BSD or GNU.
- **Interface:** `check-lines.sh <rule> [<file>...]`. `rule_regex <rule>`
  holds the three patterns, the only copy of each (R6):
  - `r9`: the old spec's R9 regex, unchanged.
  - `r12`: `^<tab>.*(--privileged|--cap-add|--device)` or
    `^<tab>(.*[^a-z_-])?(mount|losetup)([^a-z_-]|$)`, with a literal tab
    (`$'\t'`), since `\t` isn't portable ERE. The optional group lets the
    word open the recipe, the bug R9 fixes.
  - `class-block`: `class/block`.
  For each file in order it runs `LC_ALL=C grep -nHE -e <regex> -- <file>`
  with `grep`'s stderr dropped: status 0 marks a match, 1 a clean file,
  and anything else, or a path that isn't a regular file, prints
  `check-lines.sh: cannot read <file>` and marks an error (R11). It exits
  2 on an error, else 1 on a match, else 0. `LC_ALL=C` makes `[a-z]` a
  byte range in both `grep`s.

### Line rules test: `tests/scripts/check_lines.bats`

- **Job:** R12, one `@test` per acceptance example and per Interfaces
  case, each writing its line to a file under `mktemp -d`.
- **Interface:** also one case per boundary rule below: under
  `scripts/`, only `check-lines.sh` contains `losetup` or
  `(applications|components`, or `class/block` other than in the gate's
  check name `class/block only in blockdev.c`, and `scripts/check` has
  no `forbid_`; `scripts/check` names neither `kcov` nor `mull`, and
  `scripts/audit` names `gcc` or `clang` only on `MULL_CC`'s line and
  never `src/commands/org.solibre.init`; and the `BATS_PATHSPEC` lines of
  `scripts/check` and `scripts/audit` are equal.

### Gate: `scripts/check`

- **Job:** R7 and Q3.
- **Interface:** `R9_PATHS`, `R9_REGEX`, `R12_REGEX`, `forbid_lines` and
  `forbid_recipe_lines` go. The three checks keep their names and files
  and run `scripts/check-lines.sh r9 "${make_files[@]}"`,
  `scripts/check-lines.sh class-block "${block_files[@]}"` and
  `scripts/check-lines.sh r12 Makefile` on the host. The `shell tests`
  pathspec becomes `readonly BATS_PATHSPEC=('*.bats' ':!tests/build/*')`,
  declared the same in `scripts/audit`; `check_lines.bats` joins the
  shell tests through it.

### Pathgen CLI test: `tools/pathgen/tests/test_cli.py`

- **Job:** R13.
- **Interface:** `test_both_outputs_are_rendered_before_either_is_written`
  becomes `test_neither_output_is_written_until_both_are_rendered`. It
  keeps the real `render.render_make`, patches in a typed spy that reads
  both files into a list and returns the real function's result, and
  asserts the list holds both old contents, the exit is 0, and both files
  changed. The `PathgenError` import goes, as nothing else uses it.

### POSIX sh script tests: `tests/scripts/`

- **Job:** R15. `check_kconfig.bats`, `install_if_changed.bats` and
  `mkdisk.bats` run `"${TEST_SHELL:-sh}" scripts/<name>` in every `run`
  and direct call, keeping any environment prefix.

### Test-program build: the Makefile's tests section

- **Job:** build the C test programs, all or some, one compile per file,
  into a folder that persists between runs (Scope, R17, R30, R31).
- **Interface:**
  - `TEST_CC ?= gcc`: the compiler and any extra flags.
  - `TEST_OBJ ?= $(OBJ)/tests/gate`: where the programs build, in the
    `build/obj` volume (`myfoss-os-build-obj$S`; the checkouts sharing it are those with the same `$S`). The gate passes `$(OBJ)/tests/gate-<id>` and the audit `$(OBJ)/tests/mull-<id>`, where `<id>` is `scripts/checkout-id.sh`'s id of the checkout, so checkouts sharing the volume never reuse each other's objects, and the two
    compilers never share a folder.
  - `ALL_TEST_PROGRAMS`, every program, named `core/test_<m>`,
    `sys/test_<e>` and `steps/test_<t>` from the existing `CORE_TESTS`,
    `SYS_TESTS` and `STEP_TESTS`; `TEST_PROGRAMS ?=` that list, which the
    audit narrows to one program.
  - `_c-test-programs` builds `$(TEST_OBJ)/<program>` for each. Each
    source compiles to `$(TEST_OBJ)/<program>.objs/<source without .c>.o`
    with `$(TEST_CC) $(TEST_CFLAGS) $(call test_cppflags,<program>)`, the
    object rule finding its program from its stem. Every object depends
    on its program's `test_deps` and on `$(TEST_OBJ)/<program>.cc`, a
    FORCE file holding `TEST_CC`, `TEST_CFLAGS` and `TEST_CC_KEY`, written
    through the `$(file …)` and `$(INSTALL_NEW)` pattern `INIT_FLAGS_FILE`
    uses, so it changes (and the program's objects recompile) only when
    one of them does and a reused folder never links another compiler's
    objects. `TEST_CC_KEY` is empty for the gate.
    The program links with `$(TEST_CC) $(TEST_CFLAGS)`.
  - `_prune-tests` deletes `*.gcda` under `TEST_OBJ`, and every
    `<kind>/<name>` entry there that is no program's binary, `.objs`
    folder or `.cc` file; it exits non-zero when `TEST_OBJ` is outside
    `$(OBJ)`. `_c-tests` has it as an order-only prerequisite, builds
    `ALL_TEST_PROGRAMS`, runs each, then `gcovr --root .
    $(TEST_OBJ)`, which reads only that folder, as the audit's Clang
    programs in `$(OBJ)/tests/mull` write counters that GCC's gcov can't
    read. The `.gcno` files stay beside their objects.
  - Four functions of a program name, the only copies of these facts:
    `test_sources`, its `.c` list, built from `CORE_SRCS`, the fakes and
    steps wildcards, and a new `BLOCKDEV_TEST_SRCS` (`sys/files.c`);
    `test_cppflags`, `$(INIT_CPPFLAGS)`, or nothing for `core/`;
    `test_deps`, the core's headers for `core/`, else `HEADER_DEPS`; and
    `test_subject`, its R18 source, or nothing.
  - One static pattern rule over the program binaries replaces the four
    recipes, with `.SECONDEXPANSION` for `test_sources` and `test_deps`.
  - `_print-test-programs` prints one line per default `TEST_PROGRAMS`
    entry, `<program> <source>`, the source from `test_subject` or `-`
    when there is none, as `_print-init-flags` prints its flags.

### Mull config: `mull.yml`

- **Job:** the C guide's file with `excludePaths: [tests]` and no diff scoping, and no `includePaths`,
  which each program's config adds (R18).

### Audit: `scripts/audit`

- **Job:** R14, R16 to R20, R28 and R29.
- **Interface:** `MUTATION_MIN` now serves both mutation checks.
  `dev_offline [--read-only] <command>...` runs a command in the build
  image with the gate's `dev` options (`--network none`,
  `PYTHONDONTWRITEBYTECODE=1`, the repository at `/os`), mounting it
  `:ro` with `--read-only`, which also adds `--cap-drop ALL`, the
  `KEPT_CAPS` capabilities and `--security-opt no-new-privileges`; it is
  the only copy of those options in the audit. `check` empties `RESULTS`, a host `mktemp` file the audit
  removes on exit, before each check; a check appends its result lines
  to it, and `check` prints them, indented two spaces, after `ok:`, or
  after the failure output when the check fails. `passed` goes, and
  `main` has no step outside `check`. After `python mutation tests`,
  `main` runs:
  - `check 'shell coverage' shell_coverage`: removes
    `build/coverage/shell` and makes `build/coverage`, as kcov makes only
    the last folder, then runs `dev_offline env TEST_SHELL=bash kcov
    --include-path=/os/scripts build/coverage/shell bats <files>`, the
    files listed through `BATS_PATHSPEC`, as the gate lists them,
    returning if it fails. Its last step appends the R16 line to
    `RESULTS` through `dev_offline --read-only "${VENV}/python"
    /os/scripts/coverage_summary.py build/coverage/shell`, and its failure
    fails the check. The script reads the one
    `build/coverage/shell/bats.*/coverage.json`, the pattern leaving out
    kcov's `bats` link to it.
  - `check 'c mutation tests' c_mutation_tests`: captures
    `_print-test-programs`' lines, run through `dev_offline --read-only`
    with `OBJ` in a temporary folder as the gate runs
    `_print-init-flags`, and fails if that command fails or no line
    names a source. Next, one `mull_score.py check-list` run with the list
    and every listed source checks the list: a malformed line fails the check with
    R28's message, once, before any program runs, so no result line is
    printed; otherwise its output, the `unused exclusion` lines naming
    none of those sources, is kept for the end. Each program with a
    source then runs in its own
    `dev_offline --read-only` container through `MULL_PROGRAM`, an
    inline script like the gate's `INIT_FLAGS`, which:
    makes a `mktemp -d` folder for the report and the program's scratch files, and runs from `/os`; writes `/os/mull.yml`
    plus an `includePaths` entry matching only that source to a config
    in it, named in `MULL_CONFIG`; runs `make -C /os -s
    _c-test-programs` with `TESTDIR` that folder, `TEST_OBJ`
    `/os/build/obj/tests/mull-<id>` (the volume, mounted by `--obj-volume`),
    `TEST_PROGRAMS` the program, `TEST_CC_KEY` the sha256 of the config,
    `mull-runner --version` and the plugin's content, and `TEST_CC` from `MULL_CC`
    (`clang-18 -fpass-plugin=/usr/lib/mull-ir-frontend-18 -g
    -grecord-command-line`); runs `mull-runner --workers 1 --timeout
    "${MULL_TIMEOUT_MS}" --include-not-covered --mutation-score-threshold
    0 --reporters Elements` with the report written in the folder, on the program with
    the folder as its argument (`MULL_TIMEOUT_MS`, a constant such as
    10000, set well above the slowest program's run); then runs
    `"${VENV}/python" /os/scripts/mull_score.py score` with the report, the
    program, the list's path
    (`/os/src/commands/org.solibre.init/tests/equivalent-mutants.txt`), `MUTATION_MIN`
    and the source. `MULL_PROGRAM` takes the program, source, compiler,
    timeout, minimum and list as its six arguments and names them at its
    top; it escapes the source into the `includePaths` regex itself, so
    the host passes the plain source. The
    read-only mount and the working folder keep a mutant of a deleting
    edge from writing into the checkout. The programs run in
    `TEST_PROGRAMS`' order, then the kept lines follow. The check fails
    if any run fails, after running them all. Make's and Mull's output go
    to stderr, so each container's stdout holds only result lines, which
    `c_mutation_tests` appends to `RESULTS`.

### Score script: `scripts/mull_score.py`

- **Job:** R19's scoring and R28's rules, the only copy of them; the
  gate formats, lints and type-checks it with the other Python files.
- **Interface:** run as `"${VENV}/python" <path>/mull_score.py` with
  one of two subcommands: `score REPORT PROGRAM LIST MINIMUM SOURCE`,
  and `check-list LIST SOURCE...`, which prints only the
  `unused exclusion` lines naming none of the sources; a call with the
  wrong arguments prints the usage and exits 2. Typed for
  `mypy --strict`, with a `main` behind `if __name__ ==
  "__main__"`. It reads the report's mutants for the source, a missing
  report file counting as no mutants (`mull-runner`'s own failure
  already fails the container), and the list, a missing file listing
  nothing; fails on a malformed line with R28's message; leaves out each
  listed mutant that survived, the first line naming it doing so; then
  prints, in this order, `<program>: <score>% of <counted> mutants
  (<excluded> excluded)`, the score floored to one decimal place
  (`100.0` with none counted), each counted survivor in R19's form
  sorted by line, column then mutator, paths made relative by dropping
  `/os/`, and `unused exclusion: <mutant>` for each other line of that
  source, in file order; and exits 1 under `MUTATION_MIN`. Its rules are
  pure functions from the parsed mutants and the list's lines to the
  result lines, or the malformed line's message; reading the files,
  printing and `sys.exit` happen only in `main`.

### Coverage summary: `scripts/coverage_summary.py`

- **Job:** R16's summary line, the only copy of it; formatted, linted and
  type-checked with the other Python files.
- **Interface:** `coverage_summary.py DIR` reads the one
  `DIR/bats.*/coverage.json` and prints `shell coverage: <percent
  to one decimal>% of <total_lines> lines; report: DIR/index.html`; with
  none or two such files it exits 1 naming how many it found, and with
  no `DIR` it prints the usage and exits 2.
  `tests/scripts/coverage_summary.bats` checks each on fixture files.

### Audit test: `tests/scripts/audit.bats`

- **Job:** the audit's own logic for R14 to R18, R20 and R28, which no run in
  the gate shows.
- **Interface:** sources `scripts/audit`, whose `main` runs only when the
  audit is executed (`BASH_SOURCE[0] == $0`), and calls
  `shell_coverage` and `c_mutation_tests` with a fake `docker` and `git`
  on `PATH`. The fake logs its arguments, so the cases check the kcov
  line (`--network none`, `TEST_SHELL=bash`, `--include-path=/os/scripts`),
  that the old report is replaced, a failed kcov run, a failed listing, a
  list with no source, a malformed equivalent-mutant list failing before
  any program runs, a failing program not stopping the others, and the
  order of the result lines. It also checks that each Mull container and
  the listing and list-check containers get `--network none` and the
  `:/os:ro` mount, that the six arguments reach `MULL_PROGRAM` in order and
  `check-list` gets every source, and (running `make -s
  _print-test-programs` in the repository) the program-to-source mapping of
  `test_subject`. The wrapper that sources the audit is a script file, not
  `bash -c`, so the case also runs under kcov.

### Score test: `tests/scripts/mull_score.bats`

- **Job:** R19's scoring and R28's rules, without Mull (Q3).
- **Interface:** runs `scripts/mull_score.py` directly with the image's
  Python (`/opt/solibre-python/bin/python`), without sourcing the audit,
  on small Elements reports and lists it writes under
  `BATS_TEST_TMPDIR`, in the gate's shell tests. One case each for: a
  malformed line and its message; a blank line and a `#` line ignored; a
  listed survivor excluded; a listed killed mutant, a repeated line and
  a line for another source each an `unused exclusion`; a missing list;
  the `check-list` subcommand; a missing report file scored as no mutants;
  `79.9` failing and `80.0` passing under the floor;
  `100.0` with no counted mutants; and the result lines' order.

### Build image: `Dockerfile` and `tests/build/tools.bats`

- **Job:** R21, R22 and Q4.
- **Interface:**
  - A `kcov` build stage builds v43 from its release tarball, checked
    against its SHA-256, against pinned `-dev` packages; the final image
    copies `kcov` from it. A `RUN` of its own installs kcov's runtime
    libraries (`libcurl4t64`, `libdw1t64`), pinned, with a comment tying
    their versions to the stage's `-dev` packages.
  - A separate `RUN` installs pinned `clang-18` and `libclang-rt-18-dev`
    (the sanitizers), then downloads Mull 0.37.0's two Ubuntu 24.04
    `.deb`s for the architecture, `Mull-0.37.0-ubuntu-<arch>-24.04.deb`
    and `Mull-18-0.37.0-LLVM-18.1.3-ubuntu-<arch>-24.04.deb`, checks each
    SHA-256 as the opengrep step does, and installs them with `apt-get
    install`. The core package provides `mull-runner`; no link is made.
  - `tools.bats` gains `kcov runs` and `mull-runner runs`, each matching
    the pinned version in `--version`'s output.

### Scratch trees: `src/commands/org.solibre.init/tests/sys/scratch.h`

- **Job:** R23 to R26, the only cleanup the three programs use.
- **Interface:**
  - `scratch_enter`, same signature, calls `scratch_track` on the tree
    after `mkdtemp` succeeds. `scratch_track(const char *path)` copies
    the path to a header-`static` buffer and registers `scratch_cleanup`
    with `atexit` the first time only, so a test's forked child can
    point the cleanup at a tree of its own.
  - `scratch_remove(const char *path, char *failed, size_t size)` removes
    the tree depth first: `openat` with `O_DIRECTORY | O_NOFOLLOW`,
    `fdopendir`, `fstatat` with `AT_SYMLINK_NOFOLLOW`, and `unlinkat`, so
    a symbolic link is unlinked, never entered (R24). It carries on past
    a failure, and returns the first failure's negative errno with its
    path in `failed`, or 0.
  - `scratch_cleanup` calls it on the recorded tree. On a failure it
    prints `cannot remove <path>: <strerror>` to stdout, flushes stdout
    and calls `_exit(1)`, the only way an `atexit` handler can change the
    status (R25). That skips gcov's and LeakSanitizer's exit handlers, on
    that path only.
  - No `main` changes for R23: each keeps `return check_status()`.
  - **Tests,** in `sys/test_files.c`, each on a sub-tree of the
    program's own scratch tree, with `Covers: test-scaffolding R23, R24,
    R25`:
    - `scratch_remove` on a sub-tree of files, nested folders, a link to
      a file and a link to a folder, both outside the sub-tree, returns
      0; the sub-tree is gone and both targets and the file in the
      linked folder remain (R23, R24).
    - A forked child that tracks a sub-tree and calls `exit(1)`: the
      parent sees status 1 and the sub-tree gone (R23's exit path).
    - A forked child that tracks a sub-tree holding a `0500` folder with
      a file, and exits 0: the parent reads the child's stdout through a
      pipe and sees `cannot remove <that file>: Permission denied` and
      status 1 (R25). Run as root, as in the gate's container, the child
      first gives the sub-tree and a folder made to hold it to uid and
      gid 65534, changes into that folder, drops to 65534 with `setgid`
      then `setuid`, and tracks the sub-tree by a relative path, which
      the expected line then names.
    The parent flushes stdout before each `fork`.

### Earlier designs

The builder edits them in the commits that implement each part:

- `docs/specs/filesystem-hierarchy/design.md`:
  - Boundary rules: "A grep checks it." after `class/block` becomes
    "`scripts/check-lines.sh class-block` checks it."; "A `grep -E` checks
    it, and the same check runs over `scripts/mkdisk.sh`." becomes
    "`scripts/check-lines.sh r9` checks it, over the Makefile and
    `scripts/mkdisk.sh`."; the R12 bullet's "A grep checks it." becomes
    "`scripts/check-lines.sh r12` checks it, the recipe's first word
    included."
  - Testing, the step tests bullet, gains: "Two cases per program run
    `boot_run` or `session_run` and compare the fakes' event log, so a
    swapped or missing step fails."
  - Testing, the audit bullet ends: "Then shell coverage
    under kcov, and Mull over each C test program, failing under 80%
    less listed equivalent mutants (test-scaffolding R14 to R20, R27 to
    R29)."
  - Build environment gains: "`kcov` v43 built from its checksummed
    release tarball; `clang-18`, `libclang-rt-18-dev`, and Mull 0.37.0's
    two checksummed `.deb`s, which provide `mull-runner`."
  - Change log row: `| <date> | Boundary rules, Testing, Build
    environment | The line rules run through scripts/check-lines.sh; the
    step tests check run order; the audit adds kcov and Mull. |
    test-scaffolding: deferred test-reviewer findings 8, 10, 11 and 12
    (rebuild-1). |`, names in backticks.
- `docs/specs/blockdev-failed-path/design.md`:
  - Gate, the `scripts/check` bullet: "running `forbid_lines
    'class/block'` over" becomes "running `scripts/check-lines.sh
    class-block` over".
  - Gate, the `Makefile` bullet is rewritten: `test_sources` adds
    `BLOCKDEV_TEST_SRCS` for `sys/test_blockdev` in the one static
    pattern rule, which replaces the explicit rule and its copied recipe;
    `_c-test-programs` shares the variable.
  - Boundary rules: "The `scripts/check` grep above checks it." becomes
    "`scripts/check-lines.sh class-block`, run by the gate, checks it."
  - Change log row: `| <date> | Gate, Boundary rules | The class/block
    rule runs through scripts/check-lines.sh, and the blockdev test's
    extra source is a variable that `test_sources` adds in the one test
    rule, which replaces the explicit rule and its copied recipe. |
    test-scaffolding R6, R7. |`, names in backticks.

## Boundary types

- **Fakes to order tests:** `fake.events`, newline-ended lines whose
  first word is `say`, `read`, `list` or a `calls` verb, and
  `fake.events_full`.
- **Gate to `check-lines.sh`:** a rule name and paths; back, the exit
  status and `<file>:<line number>:<line>` lines.
- **Makefile to the audit:** `_print-test-programs`' lines,
  `<program> <source>` or `<program> -`.
- **Audit to the container (Mull):** the program name, its source,
  `MULL_CC`, `MULL_TIMEOUT_MS` and `MUTATION_MIN` as arguments; the
  score script's lines and exit status back.
- **Mull to the score script:** the Elements JSON report, each mutant's
  file, line, column, mutator id and status; and the equivalent-mutant
  list's lines (R28).
- **kcov to the audit:** `coverage.json` (`percent_covered`,
  `total_lines`), turned into the R16 line in one place.

## Flows

- **Gate:** the three line checks run `check-lines.sh` on the host
  (R7); `tests` runs `_c-tests`, whose step programs include the order
  cases (R1 to R5) and whose sys programs remove their trees at exit
  (R23); `shell tests` runs `check_lines.bats` (R12).
- **Audit, shell coverage:** remove the old report, kcov over bats with
  `TEST_SHELL=bash` (R14, R15), then the summary on success (R16).
- **Audit, C mutation tests:** list the programs with their sources,
  failing on an error or none (R17, R18); check the equivalent-mutant
  list once, failing on a malformed line (R28); per program, in a read-only
  container: build it with Clang and the plugin under a temporary
  folder, run `mull-runner` one mutant at a time with the folder as
  argument (R17, R29), score the report less the listed equivalents,
  pass or fail at 80% and print the score and survivors (R19, R28); the
  container's removal takes the folder (R20).
- **A sys test program:** `scratch_enter` makes the tree and registers
  the cleanup; the cases run; `return` or `exit` runs the cleanup, which
  removes the tree or fails the program (R23 to R25).

## State and concurrency

`fake` is the fakes' one global, reset by every case. The scratch path
is one `static` per program, set by `scratch_enter`, and reset only in a
cleanup test's forked child. Each Mull container owns its temporary
folder; programs, and each program's mutants, run one at a time.

## Errors

- `check-lines.sh`: exit 2 with a usage line or `cannot read`, 1 with
  the matches; the gate shows its output when it fails.
- Scratch cleanup: the `cannot remove` line and exit 1.
- Audit: kcov's, a test's or the summary's failure fails `shell
  coverage`;
  a failed or empty program list, a failed build or `mull-runner` run,
  a malformed equivalent-mutant line, or a score under the bar fails `c
  mutation tests`; `check` prints the output, as for every check.

## Dependencies

- **kcov:** shell coverage (R14), built from its pinned release.
- **clang-18 and Mull (`mull`, `mull-18`):** the C mutation tests (R17);
  `clang-18` matches Ubuntu's LLVM 18, the `clang-format-18` already
  installed.
- **Guides:** data/YAML for `mull.yml`, which the gate already lints.

## Testing

- The order tests, the scratch cleanup's tests (R23 to R25), R27's
  cases, `check-lines.sh` and the score test run in the gate; the two
  audit checks run in
  the audit, `c mutation tests` checking R27 itself. The traceability
  table maps the rest.
- **By hand in the spike and review:** R5's swaps and deletions; R23 and
  R25's edited programs; R13's moved `_write`; R28's malformed line
  through the audit, printed once with no result lines; R29 by running
  the check twice
  and comparing the result lines after `ok:`; each R28 line's ground and
  reason against its
  source; what `mull-runner` writes for a program with no mutants (a
  source with no mutation sites), which the score script must read as
  none; R17's Mull failures, each of which fails `c mutation tests`: a
  compile error added to a test program, and a `CHECK` made to fail in
  the unmutated program.
- **Confirmed in spike 1:** the spike report's table (tool versions,
  kcov over bats, Clang with the plugin, `mull-runner`'s arguments,
  BSD `grep`, buffer sizes, `trivy`).
- **To confirm in spike 2:**
  - the Elements report's path and fields (file, line, column, mutator
    id, status) and Mull's status names for survived and not covered;
  - `--workers 1` and `--timeout` give the same per-mutant results over
    three runs of each program;
  - Mull builds and runs with `/os` read-only, working in the temporary
    folder, with `make -C /os`;
  - the root case of the R25 test: dropping to uid 65534 in a forked
    child works in the gate's container, under the sanitizers and
    `--coverage`;
  - a sample of the seven programs' survivors can be killed by cases in
    their test files, without a change under `src/`.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Fake edges, Step order tests |
| R2 | Fake edges, Step order tests |
| R3 | Fake edges, Step order tests |
| R4 | Fake edges, Step order tests |
| R5 | Step order tests |
| R6 | Line rules, Gate, Line rules test (boundary case) |
| R7 | Gate |
| R8 | Line rules, Line rules test |
| R9 | Line rules, Line rules test |
| R10 | Line rules, Line rules test |
| R11 | Line rules, Line rules test |
| R12 | Line rules test, Gate |
| R13 | Pathgen CLI test |
| R14 | Audit, Gate (`BATS_PATHSPEC`), Line rules test (boundary case), Audit test |
| R15 | POSIX sh script tests, Audit, Audit test |
| R16 | Audit, Coverage summary, Audit test |
| R17 | Audit, Audit test, Test-program build, Build image |
| R18 | Audit, Mull config, Test-program build (`test_subject`), Audit test |
| R19 | Score script, Audit, Score test |
| R20 | Audit, Audit test |
| R21 | Build image |
| R22 | Build image |
| R23 | Scratch trees |
| R24 | Scratch trees |
| R25 | Scratch trees |
| R26 | Scratch trees |
| R27 | Mutant-killing cases, Fake edges, Step order tests |
| R28 | Mutant-killing cases (the list), Score script, Score test, Audit test |
| R29 | Audit (`mull-runner` settings), Mutant-killing cases |
| Q1 | All (no `src/`, `tools/` or `vendor/` file), Audit (smoke test) |
| Q2 | Fake edges |
| Q3 | Gate, Audit, Line rules test (boundary case) |
| Q4 | Build image |
| Q5 | Audit, Scratch trees |

## Boundary rules

- The old design's rules stand: the steps call only `steps/`, `sys/`,
  core and allowlisted libc functions (`nm -u`), and the step tests link
  against the fakes, which gain no symbol.
- Only `scripts/check-lines.sh` holds the line rules' patterns (R6). The
  boundary case in `check_lines.bats` checks it.
- The gate never runs kcov or Mull (Q3), and the audit builds Mull's
  programs only through `_c-test-programs`, never with compile lines of
  its own, and takes each program's R18 source only from
  `_print-test-programs`. A boundary case in `check_lines.bats` checks
  all three (`MULL_CC` aside; no `src/commands/org.solibre.init` in the audit).
- The audit's containers get the gate's offline options only through
  `dev_offline`, and Mull's run only with the repository read-only.
- The gate and the audit run the same bats files: a boundary case in
  `check_lines.bats` checks their `BATS_PATHSPEC` lines are equal.
- Only `test_sources`, `test_cppflags`, `test_deps` and `test_subject`
  map a test program to its sources, flags, prerequisites and R18
  source; `_c-tests`' rule, `_c-test-programs` (objects included) and
  `_print-test-programs` use them.
- The C test programs use no cleanup but `scratch.h`'s (R26).

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-09 | Build image | kcov comes from a `kcov` build stage (v43, SHA-256 checked) because Ubuntu 24.04 has no package. Mull needs two `.deb`s per architecture, `Mull-0.37.0-ubuntu-<arch>-24.04.deb` and `Mull-18-0.37.0-LLVM-18.1.3-ubuntu-<arch>-24.04.deb`, plus `libclang-rt-18-dev` for the sanitizers. The package already provides `mull-runner`, so no link is made. | spike: `apt-cache policy kcov` is empty on both architectures; `mull-18` depends on `mull (= 0.37.0)`; `/usr/bin/mull-runner` exists. |
| 2026-11-09 | Test-program build | One static pattern rule over the three programs' binaries replaces the four rules, with `.SECONDEXPANSION` for `test_sources` and `test_deps` (a new function: the core's headers, or `HEADER_DEPS`). Objects are `<program>.objs/<source>.o`, so the object rule finds its program from its stem. | spike: one rule is the single copy of the mapping, and checkmake and `--warn-undefined-variables` accept it. |
| 2026-11-09 | Audit | The audit creates `build/coverage` before kcov, which makes only the last folder. `coverage.json` is at `build/coverage/shell/bats.<hash>/coverage.json`, so the summary reads the one such file. | spike: kcov failed with "Can't write helper" without the parent; there is no merged file for a single command. |
| 2026-11-09 | Approach, Mutant-killing cases (new), Audit, Boundary types, Flows, Errors, Testing, Traceability | Mull runs with one worker, a fixed timeout and threshold 0, writing its Elements report; `MULL_SCORE` scores it less `equivalent-mutants.txt` and prints scores and survivors; new C cases bring each program to 80%. | spike-1: spec-reviewer 1; main agent's decision on the Mull results (spec R27 to R29). |
| 2026-11-09 | Audit | The program list's status is checked and an empty list fails. | spike-1: bug-reviewer 1. |
| 2026-11-09 | Audit, Boundary rules | One `dev_offline [--read-only]` helper holds the offline container options; the coverage summary runs through it in the image and reads `bats.*/coverage.json`; the listing and Mull run read-only, Mull working in its temporary folder with `make -C /os`. | spike-1: architecture-reviewer 1 and 4, spec-reviewer 5, bug-reviewer 4, security-reviewer 1. |
| 2026-11-09 | Test-program build, Audit, Boundary rules, Line rules test | A `test_subject` function gives each program's R18 source; `_print-test-programs` prints `<program> <source>` lines and the audit's `mull_source` and `INIT_SRC` go; a boundary case keeps `src/commands/org.solibre.init` out of the audit. | spike-1: architecture-reviewer 3. |
| 2026-11-09 | Test-program build | Objects depend on their program's `test_deps` and on a `TEST_CC` file rewritten when `TEST_CC` changes. | spike-1: architecture-reviewer 2, bug-reviewer 3. |
| 2026-11-09 | Build image | kcov's runtime libraries get their own `RUN`, apart from Clang and Mull. | spike-1: architecture-reviewer 5. |
| 2026-11-09 | Approach, Test-program build, Build image, Earlier designs | The body now says what the first three rows changed; the text for the filesystem-hierarchy design drops the `mull-runner` link. | spike-1: architecture-reviewer 6. |
| 2026-11-09 | Scratch trees, Testing, State and concurrency | `scratch_track` lets a forked child point the cleanup at its own tree; `test_files.c` gains tests of removal, links, the exit path and the `cannot remove` line, the last dropping to uid 65534 when root. | spike-1: spec-reviewer 2. |
| 2026-11-09 | Audit, Testing | `c mutation tests` keeps its result lines in a host temporary file and `main` prints them after `ok:`; a last `MULL_SCORE` run reports exclusions for no program's source; repeats are unused; a missing list excludes nothing; scores are floored to one decimal and survivors sorted. | spec-4: spec-reviewer 1 to 3 (spec R19, R28, R29, Interfaces). |
| 2026-11-09 | Line rules test | The R6 boundary case also covers `class/block` outside `check-lines.sh`. | spike-1: spec-reviewer 7. |
| 2026-11-09 | Audit, Testing | The list-only `MULL_SCORE` run comes first, so a malformed line fails the check once, before any program runs; its lines are printed after the programs'. | spec-5: spec-reviewer 1 (spec R28). |
| 2026-11-09 | Audit | `MULL_SCORE` prints the score line, the survivors, then the source's `unused exclusion` lines, as the spec's Interfaces order them. | spec-5: spec-reviewer 2. |
| 2026-11-09 | Audit, Score test (new), Testing, Traceability | `MULL_SCORE` keeps its rules in pure functions and takes the list's path; `main` runs only when the audit is executed; `mull_score.bats` tests R19's scoring and each R28 rule without Mull. | design-2: architecture-reviewer 1. |
| 2026-11-09 | Audit | `check` prints each check's lines from one `RESULTS` file after `ok:` or the failure output; the coverage summary is `shell_coverage`'s last step, and `passed`, the extra `failed+=` and `mull-results` go. | design-2: architecture-reviewer 2. |
| 2026-11-09 | Audit | The Mull container runs from `/os` (read-only), as `gitProjectRoot: .` is relative to the working folder; `mull-runner` adds `--include-not-covered`, so a mutant on an uncovered line is reported as `NoCoverage` rather than left out; the report is `<folder>/report.json`, `files./os/<source>.mutants[]` with `mutatorName`, `location.start.line` and `.column`, `status` (`Killed`, `Survived`, `NoCoverage`, `Timeout`, `RuntimeError`, `CompileError`, `Ignored`). | fix round: built and run (spike report, Fix round). |
| 2026-11-09 | Mutant-killing cases | Cases start from the spike's killing cases; a survivor is listed only on one of R28's grounds, its reason naming it, and any other survivor stays counted. | spike-2: spec-reviewer 1 and 2, bug-reviewer 1 (spec R27, R28). |
| 2026-11-09 | Approach, Audit, Score script (new), Score test, Boundary types, Traceability | `MULL_SCORE` becomes `scripts/mull_score.py`, which the gate formats, lints and type-checks; the audit and `mull_score.bats` run it by path, and the audit's `main` guard goes. | spike-2: architecture-reviewer 1. |
| 2026-11-09 | Score script, Score test, Testing | A missing report file is a program with no mutants, with its own score test case; the rebuild confirms what `mull-runner` writes when it finds none. | spike-2: bug-reviewer 4. |
| 2026-11-09 | Testing | The `core/test_path` 80%/100% question is dropped; the flip did not recur. | spike-2: spec-reviewer 3. |
| 2026-11-09 | Testing | By hand: a compile error and a failing unmutated program each fail `c mutation tests`. | spec-6: spec-reviewer 1 (spec R17). |
| 2026-11-09 | Audit, Score script, Coverage summary (new), Audit test (new), Earlier designs | The audit's `main` guard returns so `audit.bats` can call its functions with a fake `docker`; the coverage summary moves to `scripts/coverage_summary.py`; `mull_score.py` takes `score` or `check-list`, and `MULL_PROGRAM` names its arguments and escapes the source itself. The earlier designs' text now matches the Makefile and the row prescribed here. | rebuild-1: spec-reviewer 1, 2, 3 and 4, architecture-reviewer 1 to 4, idioms-reviewer 2, cleanliness-reviewer 1 to 3. |
| 2026-11-09 | Audit test, Traceability, Mutant-killing cases | `audit.bats` runs its wrapper from a script file so `shell coverage` passes under kcov (`bash -c` failed on `BASH_SOURCE` with `set -u`); it also checks the containers' network and read-only mount, the arguments, and the `test_subject` mapping; the Score test text says `check-list`; the sort's equal-names case goes and `listing.c:20:45` is listed on ground (d), the names being unique. | rebuild-2: spec-reviewer 1 to 4, test-reviewer 1 to 3. |
| 2026-11-10 | Test-program build | The programs build into a persistent `TEST_OBJ` with a flags file per program; `_prune-tests` zeroes coverage counters; `_step-imports` checks the build's own objects. | User request: cache the test builds (spec R30, R31). |
| 2026-11-10 | Audit, Test-program build | `dev_offline` takes `--obj-volume`; `MULL_PROGRAM` builds into `build/obj/tests/mull` with a `TEST_CC_KEY` of the config and the source's diff, and keeps the report and scratch files in a temporary folder (spec R20, R32). | User request: cache the Mull builds between audits. |
| 2026-11-10 | Test-program build, Audit | The gate's and the audit's `TEST_OBJ` carry the checkout's id (`scripts/checkout-id.sh`). | bug-reviewer 6 (build-cache-1). |
| 2026-11-10 | Mull config, Audit | `mull.yml` has no `gitDiffRef`/`gitProjectRoot`; the program script no longer reads a diff, and `TEST_CC_KEY` omits it (spec R18, R32). | User decision: mutate all init code. |
| 2026-11-14 | Test-program build (`TEST_OBJ`) | `TEST_OBJ` lives in the `myfoss-os-build-obj$S` volume, and the checkouts sharing it are those with the same `$S`. | parallel-checkouts R27: each worktree has its own Docker names. |
| 2026-11-17 | Audit, Score script | A program's source may be several, joined by commas: `MULL_PROGRAM` writes an `includePaths` entry for each and `mull_score.py` scores the mutants of all of them together, with the list's lines for each (scene-workers Q1: the generated codecs). | Building scene-workers 6.7. |
| 2026-11-17 | Audit (`MULL_PROGRAM`, `MULL_SCORE`) | The runner is the container's first process (`exec mull-runner`), with its report in the volume, and a second container, `MULL_SCORE`, scores it; a mutant of the seat helper's sweep over the display's processes ends every process it can reach, and only the first process of a container ignores that (scene-workers Q1: `seat-process/test_process_ops`). A program whose run fails is not scored. | Building scene-workers 6.7. |
| 2026-12-13 | Fake edges: `src/commands/org.solibre.init/tests/fakes/`, Step order tests: `src/commands/org.solibre.init/tests/steps/`, Mutant-killing cases: the C test programs, Line rules test: `tests/scripts/check_lines.bats`, Pathgen CLI test: `tools/pathgen/tests/test_cli.py`, Scratch trees: `src/commands/org.solibre.init/tests/sys/scratch.h`, Boundary rules, Change log | Paths moved by source-layout. | source-layout R14. |

