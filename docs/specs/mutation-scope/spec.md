# Spec: mutation-scope

## Summary

The audit's `c mutation tests` check mutates every C test program (261
today) on every audit. This task has it take up only the programs whose
inputs the branch changed against its base, and moves the whole-tree run
to a new command the user starts by hand, `scripts/mutation`, with the
same reuse, score minimum and result lines. The audit's `python mutation
tests` and `shell coverage` checks are removed, by the user's explicit
decisions (R24, R26), and so is every bats test, with the gate's and
the audit's checks that ran them (R36 to R40). Whoever
runs the audit uses the result: vibes' audit, which runs
`scripts/audit` and needs no change, and developers.

Evidence (`.vibes/ideas/mutation-scope-middle-ground.md`): follow-up 1's
audit spent 2,242 of 4,022 s in `c mutation tests`; follow-up 2's first
audit, after a store trim, 8,409 of 11,039 s, and audit A 16,915 s.
Without whole-tree C mutation an audit takes about 30 to 35 minutes.

The user's standing rule is that no check is removed. The user chose this
task (2026-12-12, "the middle ground"): whole-tree C mutation moves to
`scripts/mutation`, and isn't removed. Python mutation testing is the
one exception: the user removed it explicitly the same day (R24).

## Scope

**In scope:**

- The `c mutation tests` check in `scripts/audit`, the new
  `scripts/mutation`, the Makefile where they need it, and their tests
  under `tests/scripts/`; the design's new pieces for them (a scope tool
  under `tools/` with its tests, a file holding R4's settings and step
  scripts) and the gate's boundary rules for those pieces.
- The README, `docs/README.md`, and the `Now:` lines and change log rows
  R23, R25 and R27 give earlier specs and designs.
- Removing Python mutation testing (R24): the audit's `python mutation
  tests` check, its code, mutmut's config in `pyproject.toml`, and the
  tests of those.
- Removing the audit's `shell coverage` check (R26): its kcov run, the
  merge, the summary and its report, and the tests of those. Not the bats
  tests themselves or anything `scripts/check --all` uses.
- Removing every bats test and what runs them (R36 to R40): the bats
  files outside `docker/`, the gate's `shell tests` and `sandbox` checks,
  the audit's `build outputs` and `amd64 tools` checks,
  `scripts/test-one`'s bats forms, and the docs.

**Moved to a later task (follow-ups 9 and 3, combined):** the dev image
change that removes kcov, mutmut and bats, the unused `coverage` and
`mutmut` step kinds and the work volume's `coverage/` folder, the step
sandbox's own bats tests under `docker/`, and `.editorconfig`'s
`[coverage/**]` section.

**Out of scope:**

- Every other audit check. The Python unit tests, their coverage floor
  and every other Python gate stay as they are.
- What happens to a program taken up: its build reuse
  (mutation-build-reuse), inputs recording, pass record (gate-speed-3
  R12) and scoring, which stay as they are.
- Mutating only changed lines: a program taken up is mutated over its
  whole source, as the user decided on 2026-11-10 (test-scaffolding,
  Assumptions).
- The vibes plugin.

## Definitions

- **Program:** a C or C++ test program the Makefile lists with a source
  to mutate (`_print-test-programs` gives one other than `-`).
- **Base:** the merge base of `HEAD` and the local branch `master`
  (`BASE_BRANCH` in `scripts/audit`), the base `python mutation tests`
  diffed against before R24.
- **Branch change:** a path that differs between the base and the
  working tree: changed in a commit since the base, staged, unstaged, or
  new and not ignored. An added, modified or deleted path counts, and a
  rename counts as both its old and its new path.
- **Changed program:** a program that R3 to R5 say a branch change
  reaches. Every other program is **left out**.
- **Test bundle folder:** a folder `src/<kind>/<name>/tests/` where
  `src/<kind>/<name>/` is a bundle, such as
  `src/commands/org.solibre.init/tests/`. Now: source-layout R38.
- **Taken up:** gate-speed-3 R35's `<m>`: the programs the check builds or
  reuses and mutates or keeps.

## Requirements

### Which programs the audit takes up

- **R1:** The audit's `c mutation tests` takes up only the changed
  programs, in the listing's order. No step plans, builds, records or
  mutates a left-out program. Acceptance: on a branch whose only change
  is `src/commands/org.solibre.init/tests/core/test_path.c`, the check takes up
  `core/test_path` alone.
- **R2:** A program is changed when a branch change is one of its own
  inputs:
  - a file in its source list (`test_sources`: its test source and every
    source it compiles), or a source it mutates (its subject, or each of
    a joined subject's sources);
  - a header any of its units included, as the gate's last build in the
    checkout instance the audit runs in recorded it (the units' header
    lists `scripts/test-one` reads), which for a child worktree is its
    parent's and may be of another tree. When the gate's test folder
    holds no header lists, every changed header reaches every program;
  - a file in the test bundle folder that holds its test source, or in
    `src/<kind>/<name>/` (its `tests/` included) of a bundle it compiles a
    source of, other than a C or C++ source or header, a `.bats`, `.py` or
    `.md` file, or a file under a `docs/` folder;
  - a deleted or renamed-away C or C++ source or header in a folder that
    holds one of its sources, or that one of its `-I` flags names.
  Now: source-layout R38.
- **R3:** A generated file is one the Makefile makes under the build
  tree that a program compiles (its source list) or that its header
  lists name, or a file `_references` makes for the programs' runs (the
  decoded reference images). Each generated file's inputs are the
  repository files among the prerequisites of the Makefile rule that
  makes it, followed through the rules of any generated prerequisite,
  the sources of the tool its recipe runs (such as `tools/pathgen/`,
  `tools/protogen/`, `tools/imagecmp/`) included. A branch change to one
  of those inputs counts as a change to that generated file: for R2's
  sources and headers when it is compiled or included, and for R2's
  data, as a file of the folder its image was decoded from, when
  `_references` makes it. Acceptance: a branch whose only change is
  `config/paths.kdl` takes up exactly the programs whose header lists
  name the generated `paths.h`; one whose only change is under
  `tools/imagecmp/` takes up exactly the programs R2's data rule gives
  for a file in `src/<kind>/<display bundle>/tests/references/`.
- **R4:** Every program is changed when a branch change is: the
  `Makefile`, `mull.yml`, `scripts/mull_score.py`, the equivalent-mutant
  list (`src/commands/org.solibre.init/tests/equivalent-mutants.txt`), the
  `Dockerfile` or any file under `docker/` or `vendor/`; a change to the
  value of `MUTATION_MIN`, `MULL_TIMEOUT_MS`, `MULL_CC`, `MULL_CXX` or
  `EQUIVALENT_MUTANTS`; or a change to the text of any of the scripts
  the check's steps run (`MULL_KEY`, `MULL_PROGRAM`, `PLAN_BUILDS`,
  `MULL_SCORE`, `PRINT_PROGRAMS`). These values and scripts are compared
  wherever the design puts them, in `scripts/audit` or a file it shares
  with `scripts/mutation`; any other change to that file doesn't count,
  and neither does a change only to comment or blank lines, in those
  scripts' text included.
  Now: mutation-scope-narrow R1.
- **R5:** No other branch change makes a program changed. Acceptance: a
  branch that changes only `README.md`, `tools/store/tests/test_trim.py`,
  `tools/store/trim.py` and the parts of `scripts/audit` R4 doesn't name
  leaves every program out.
- **R6:** When there is no base, because `master` doesn't exist or shares
  no commit with `HEAD`, every program is changed, and the line
  `no merge base with master: every program taken up` comes just before
  R11's line. On `master` itself the base is `HEAD`, so only uncommitted
  changes count.
- **R7:** When git fails other than as R6 says, the check fails with
  git's message before any program is planned, built or mutated, and the
  store is still trimmed (R9).
- **R8:** When `MUTATION_PROGRAMS` is set and not empty, the check takes
  up the programs it names as two-instances R47 says, changed or not;
  R1 to R7 and R11's `left out` line don't apply.
- **R9:** As before: the equivalent-mutant list is checked against every
  program's source, left-out ones included, before any program is
  mutated, and the store is trimmed after the check, whatever its result
  and whether or not a program was taken up.

### What the audit prints

- **R10:** Each program taken up gives its result lines, and the
  `mutating <program>` time line, as before.
- **R11:** Just before mutation-build-reuse R13's `built` line comes
  `left out <l> of <t> programs, unchanged on this branch`, `<t>` being
  every program and `<l>` those left out, `0` included, so `<l>` plus
  R35's `<m>` is `<t>`. The `reused` line stays the last.
- **R12:** When no program is changed, the check runs no plan or
  mutation step, passes unless the listing, R7's git step, R9's list
  check or the trim fails, and still
  prints R11's line and the lines after it, with `<m>` 0:
  `left out <t> of <t> programs, unchanged on this branch`,
  `built 0 of 0 programs, the rest unchanged since they were built`,
  `inputs unknown for 0 of 0 programs` and
  `reused 0 of 0 programs, unchanged since they passed`. The check fails
  with `no C test program has a source to mutate` only when the listing
  gives no program, or R8's names none, as before.

### The whole-tree command

- **R13:** `scripts/mutation` runs the `c mutation tests` check over
  every program, as the audit's check did before this task: the same
  listing, equivalent-mutant list check, build reuse, inputs recording,
  pass records, minimum score, Mull timeout, result lines, failure
  messages and trim, and `MUTATION_PROGRAMS` as two-instances R47 says. It
  prints neither R6's nor R11's line.
- **R14:** It takes no argument. Any argument prints
  `usage: scripts/mutation` on stderr and exits 2, running nothing.
- **R15:** It prints the check as `scripts/audit` prints one: its time
  lines, its output when it fails, its result lines indented by two
  spaces, then the slowest-steps summary. It exits 0 when the check
  passes; otherwise it prints `Failed: c mutation tests` on stderr and
  exits 1.
- **R16:** It checks the disk floor, runs in the checkout's instance, and
  cleans up on every exit, an interrupt included, as `scripts/audit` does,
  at the audit's lower priority (gate-speed-3 R21, R22): a niceness 10
  above its own and CPU weight 10.
- **R17:** It needs no earlier command: in a checkout whose instance has
  run no gate, build or audit, it passes wherever an audit's
  `c mutation tests` on the same tree would. Acceptance: in a new
  worktree, `scripts/mutation` with `MUTATION_PROGRAMS=core/test_path`
  exits 0 as its first command. What it runs first is the design's
  choice; any such step is timed and reported as the audit reports a
  check, and its failure exits 1.
- **R18:** It is a run, as two-instances R26 defines one for the audit:
  it holds the same fixed folders an audit run in that checkout holds
  (its scratch folder, `mutants/`, `coverage/` and `reports/`), each
  emptied when it starts, as R26 says, until it ends. So
  while any run holding one of those folders runs in the same instance
  (an audit, another `scripts/mutation`, or a `scripts/check` in the
  checkout itself, which shares its build and scratch folders), the
  later one prints the README's `waiting for <what>: in use by <script>
  (pid <n>)` and goes on when the other ends.
  Now: lint-test-caches R19.

### Documents

- **R19:** The README's "The audit's mutation check" bullet says that the
  check takes up only the programs whose inputs the branch changed
  against `master`, names R11's line, and says `scripts/mutation` runs
  the check over every program by hand, with the same reuse, minimum and
  result lines: whole-tree C mutation moved there and wasn't removed.
  Now: mutation-on-request R1 to R3.
- **R20:** `scripts/audit`'s opening comment says it mutation-tests the C
  test programs the branch changed, and that `scripts/mutation` mutates
  them all. `scripts/mutation`'s opening comment says what it runs and
  that the audit runs only the changed programs.
  Now: mutation-on-request R1 to R3.
- **R21:** The README's audit paragraph (after its `gate` step sentence)
  names `scripts/mutation` and when to run it: before merging a task the
  audit took up few programs for, or to check the whole tree. The store's
  cap bullet names `scripts/mutation` among what trims the store, and the
  sentence that `scripts/check --all` runs every check "as the audit
  does" adds that the audit's C mutation takes up only changed programs.
  Now: mutation-on-request R1 to R3.
- **R22:** `docs/README.md`'s Specs list gains `mutation-scope`.
- **R23:** These gain a last line `Now: mutation-scope R<n>.`, joined to
  any `Now:` line they have, and each spec one change log row naming this
  task:
  - test-scaffolding R17 (R1, R13), its Base branch definition (R1, R13)
    and its 2026-11-10 user decision in Assumptions (R1, R13: each
    program taken up is still mutated over every line);
  - two-instances R26 (R18) and R47 (R8, R13);
  - gate-speed-3 R35 (R11, R12), its Interfaces bullet on `scripts/audit`
    (R11), and its Summary's and Constraints' "No check is removed"
    (R13);
  - audit-unknown-inputs R6 (R12) and R7 (R1);
  - mutation-build-reuse R13 (R11);
  - the `inputs-entry` rule in gate-speed-3's and mutation-build-reuse's
    designs (Boundary rules), and gate-speed-3's design's rule that only
    `scripts/audit` uses `start-priority.sh`: `scripts/mutation` reaches
    both only through `scripts/audit`, as this task's design says.

### Removing Python mutation testing

- **R24:** The audit no longer runs a `python mutation tests` check, and
  no command runs mutmut: `scripts/mutation` doesn't either. The check,
  its code and its config (`pyproject.toml`'s `[tool.mutmut]`) go, with
  their tests. The mutmut package and the `mutmut` step kind stay,
  unused, until the later task (Scope). The Python unit tests, their
  markers and their coverage floor stay. Acceptance: an audit's output
  has no `python mutation tests` line, and neither `scripts/audit` nor
  `pyproject.toml` names mutmut.
  Now: lint-test-caches R18, R19.
- **R25:** These gain a last line `Now: mutation-scope R24.` (Python
  mutation testing was removed), joined to any `Now:` line they have, and
  each spec or design one change log row: two-instances R28 and its
  design's `mutmut` row in Kinds; test-scaffolding Q3 ("Python mutation
  80%") and its Assumption naming the Python mutation tests' bar;
  process-identities Q1's Python gates; gate-speed-3's Summary and
  Constraints "No check is removed", beside R23's line.

### Removing the shell coverage check

- **R26:** The audit no longer runs a `shell coverage` check: nothing runs
  the bats files under kcov, merges kcov's parts, prints the `shell
  coverage:` summary line or writes `build/coverage/shell/`. Its code in
  `scripts/audit`, `scripts/coverage_summary.py` and its tests, and the
  audit's cleanup of `build/coverage/shell-parts` go. kcov, the
  `coverage` step kind and the `coverage/` folder stay, unused, until the
  later task (Scope). Acceptance: an audit's output has no
  `shell coverage` line, and `scripts/audit` names neither kcov nor
  `coverage_summary`.
  Now: lint-test-caches R16, R19.
- **R27:** These gain a last line `Now: mutation-scope R26.` (the audit's
  shell coverage check was removed), joined to any `Now:` line they have,
  and each spec one change log row: test-scaffolding R14, R15 (the
  coverage run that set `TEST_SHELL=bash`), R16, its Interfaces' summary
  line and its two Assumptions on shell coverage; gate-speed R13;
  two-instances R25 (what shell coverage leaves out), R29 and R49 (the
  audit's six shards); fewer-audit-containers R3; audit-fixes R6;
  console-shell Q3; and gate-speed-3's Summary and Constraints "No check
  is removed", beside R23's and R25's lines.

### Bats files only for infrastructure changes

- **R28:** Removed: R36 deletes every bats file (the user's decision of
  2026-12-13), so no rule chooses which run.
- **R29:** Removed: as R28.
- **R30:** Removed: as R28.
- **R31:** Removed: as R28.
- **R32:** Removed: as R28.
- **R33:** Removed: as R28.
- **R34:** Removed: as R28.
- **R35:** Removed: as R28.

### Removing the bats tests

- **R36:** No bats file is left outside `docker/`: every `*.bats` file
  goes, with `tests/scripts/`, `tests/build/` and `tests/host/` and the
  helpers in them (`shard.bash`, `instance_support.bash`,
  `disabled_applets.bash`). Nothing runs bats any more:
  - `scripts/check` loses its `shell tests` and `sandbox` checks, the bats
    lists and settings (`BATS_PATHSPEC`, `HEAVY_BATS`, `STATIC_BATS`,
    `BATS_SHARDS`, the shards' `--tmp` options, `BATS_JOBS`), the
    functions that choose, shard and run bats files, the heavy files'
    `skipped:` lines and the `host-tests` line rule. `--static` runs every
    check but the unit tests, as before, with no bats file.
  - `scripts/audit` loses its `build outputs` and `amd64 tools` checks.
  - `scripts/test-one` takes no bats file or bats test: such an argument
    is a usage error, exit 2, with its usage line.
  Now: lint-test-caches R17.

  The `docker/` files (the sandbox tests, `bats` in the image) stay, for
  the later image task (Scope). Acceptance: `git ls-files '*.bats'` lists
  only files under `docker/`; a full run and an audit start no bats
  process.
- **R37:** What the removed checks verified, recorded as what is no
  longer checked:

  | Check | Ran | Verified |
  | --- | --- | --- |
  | gate `shell tests` | `tests/scripts/*.bats` | every script under `scripts/` and the instance library; the Makefile's goals (paths, identities, vendor folders, toolchain, seed, offline builds, targets, the no-op build, the test cache, fuzz harnesses, reference image and fuzz seed updates); the smoke test's scripts against a fake QEMU; the line rules' patterns; and OS content: every app manifest valid (`manifests.bats`, `check_app_manifests.bats`), the bundles' API pages (`docs.bats`), the README's sentences (`readme.bats`), each font bundle's list naming files it holds, vendored packages and a licence (`font_fragments.bats`) |
  | gate `sandbox` | `tests/host/*.bats`, which start `docker/step-sandbox/tests` | a step's isolation: its capabilities, mounts, read-only paths and limits, and that tests create no container or volume |
  | audit `build outputs` | `tests/build/*.bats`, after `make build` | **the OS's build outputs**: the edition image's exact listing, types, modes and ownership, its LZ4 compression and zero UUID and time, copies of licences, manifests, fonts, xkb data and quirks, each ELF file's architecture, interpreter, NEEDED, RUNPATH and no RPATH or build path, libudev's exports, no exception symbols, static `init` and `sandbox-check`, toybox's links and disabled applets, Bash's build options (`edition_image.bats`); the disk's GPT, size, FAT32 boot partition with exactly its three files, main partition layout, byte copy of the image and ownership (`disk.bats`); the initramfs's format, entries and static `/init` (`initramfs.bats`); the UKI's sections, kernel, initramfs, command line and os-release (`uki.bats`); toybox's config (`toybox_config.bats`); the terminal descriptions (`terminal_description.bats`); libxkbcommon's folders (`xkbcommon.bats`); and which components a build remakes for each kind of change (`component_rebuilds.bats`) |
  | audit `amd64 tools` | `tools.bats`, `sandbox_check.bats`, `toolchain.bats` on the amd64 root file system | the dev image's tools run on x86-64; `sandbox-check`'s usage and cases; the target toolchain: exceptions and RTTI don't compile, the runtime has no exception symbols, a library throw aborts, a failed hardening check traps, native variants likewise |

  The build, the C and C++ unit tests, the Python tests, every other
  gate and audit check, and the audit's real smoke boot stay.
- **R38:** Every line rule keeps a breach that bites. The three breaches
  whose `Test:` line names a bats test change: the rules of
  `full-run-pass-source` (only `scripts/check` and `scripts/audit` source
  `full-run-pass.sh`) and `native-prefix-in-checkout` (every native prefix
  the Makefile sets lies inside the checkout) become `scripts/check`
  checks, and their breaches name them by a `Check:` line;
  `helper-imports-streams`' breach, which proved a bats test of
  `check-helper-imports.sh` and no gate rule, goes. The `host-tests`
  rule's breach goes with its rule. Acceptance: `rules-bite` with no
  option prints `BITES` for every patch left.
- **R39:** Nothing outside `docker/` and `docs/` names a removed bats
  file: the scripts' `# Test:` lines naming one go, and so do the line
  rules' file-list exclusions of `check_lines.bats` and `audit.bats`,
  `.editorconfig`'s `[*.bats]` section, the Makefile's `*.bats`
  exclusions and comments, and GLOSSARY's Heavy bats file.
- **R40:** The README says the gate and audit run no bats tests, drops
  the heavy and static bats files, `scripts/test-one`'s bats forms, the
  `sandbox` check and bats-core from the host's prerequisites, and names
  the audit's checks as they are. Each requirement of an earlier spec that
  names a bats file, a bats test, or the `shell tests`, `sandbox`, `build
  outputs` or `amd64 tools` check gains `Now: mutation-scope R36.` (or a
  `Now:` line joined to the one it has), and each such spec a change log
  row.

## Interfaces

- `scripts/mutation`: no argument; environment `MUTATION_PROGRAMS`,
  `SOLIBRE_STORE_CAP_GB` and `SOLIBRE_DISK_FLOOR_GB` as for the audit.
  Exit 0 (passed), 1 (failed), 2 (usage: `usage: scripts/mutation` on
  stderr).
- The end of the audit's `c mutation tests` result lines:

  ```text
  no merge base with master: every program taken up
  left out <l> of <t> programs, unchanged on this branch
  built <b> of <m> programs, the rest unchanged since they were built
  inputs unknown: <program>: <reason>
  ...
  inputs unknown for <k> of <m> programs
  reused <n> of <m> programs, unchanged since they passed
  ```

  The first line only as R6 says; `scripts/mutation` prints neither of
  the first two. Every other result line, option and exit status of
  `scripts/audit` is unchanged; it has no `python mutation tests` check
  (R24) and no `shell coverage` check (R26).
- `scripts/check` has no `shell tests` or `sandbox` check, and the audit
  no `build outputs` or `amd64 tools` check (R36). `scripts/test-one`
  refuses a bats file or test with its usage line and exit 2.

## Quality requirements

Each is measured once, at the finish, on the M4, warm, after a passing
`scripts/mutation` run on the base.

- **Q1:** On an audit of a branch whose changes reach no program, such as
  one that changes only `README.md`, `c mutation tests` takes at most
  180 s (baseline: follow-up 1's audit, 2,242 s).
- **Q2:** On an audit of a branch that changes only
  `src/commands/org.solibre.init/tests/core/test_path.c`, `c mutation tests` takes at
  most 240 s more than its `mutating core/test_path` time line, and its
  R11 line is `left out <t - 1> of <t> programs` (baseline: audit A,
  16,915 s).
- **Q3:** Removed: R36 removes the bats files whose time it measured.

## Constraints

- No check is removed but `python mutation tests` (R24), `shell
  coverage` (R26), and the gate's `shell tests` and `sandbox` and the
  audit's `build outputs` and `amd64 tools` (R36), each the user's
  explicit decision: whole-tree C mutation stays, in
  `scripts/mutation` (the user's decision, Summary); every other audit
  check runs as before.
- Bash for `scripts/mutation`, sharing the check's code with
  `scripts/audit` rather than copying it (the gate's `duplication` check);
  its Python tests name `Covers: mutation-scope R<n>`; no bats test is
  added (R36).
- The store is only added to, and this task adds nothing to it (ADR
  0006). Steps stay in the checkout's instance, sandboxed per step (ADR
  0007).
- Vendor sources stay unmodified, nothing under `src/` changes but
  comments that name a removed bats file (R39), and the vibes plugin
  isn't changed.

## Assumptions

- The user's decision (2026-12-12): the audit's C mutation takes up the
  changed programs only, and the whole tree moves to a command run by
  hand. Not chosen: the whole tree in every audit, as today.
- The user's explicit decision (2026-12-12), overriding their standing
  rule that no check is removed, for this one check: Python mutation
  testing is dropped entirely (R24). The OS is written in C; the Python
  in the repository is only build and gate tooling (`tools/store`,
  `tools/inputtrace`, the scope tool), so mutation-testing it isn't
  needed. Its unit tests stay in the gate. Not chosen: keeping it in the
  audit; running it from `scripts/mutation` over the changed modules, or
  over all of `tools/`.
- The user's explicit decision (2026-12-12), the same override of "no
  check removed": the audit's `shell coverage` check is dropped entirely
  (R26). It re-ran every bats file under kcov to measure the scripts'
  line coverage, taking 942 to 1,416 s an audit; the scripts are build
  and gate tooling, not the OS, and the same bats tests still run in
  `scripts/check --all`. The fuzz check stays in the audit. Not chosen:
  keeping it in the audit; moving it to `scripts/mutation` or a command
  of its own.
- The user's decisions (2026-12-12): kcov and mutmut are to be removed
  entirely, the dev image rebuilt, and that work lands in a later task
  that combines follow-ups 9 and 3, not in this one (Scope). Until then
  kcov, mutmut, their step kinds and the `coverage/` folder stay,
  unused. Not chosen: rebuilding the image in this task.
- The user's explicit decision (2026-12-13), overriding "no check
  removed": every bats test goes, with the machinery that runs it (R36 to
  R40), replacing the 2026-12-12 decision to run bats only for
  infrastructure changes (R28 to R35, now removed). Their reason: bats
  tests the shell scripts, not the OS ("nuke that shit"). Asked to choose
  between the two slow files, all bats, or keeping them, they chose all.
  R37 records what is no longer checked, the OS's build outputs among it.
  Not chosen: removing only `smoke_test.bats` and `make_noop_build.bats`;
  running bats only for infrastructure changes; keeping them.
- Unattended decision: the audit's `amd64 image` check stays, though its
  amd64 root file system served only `amd64 tools`: it still shows the
  dev image builds for x86-64 (two-instances R38). Not chosen: removing
  it with `amd64 tools`.
- Unattended decision: the two line rules proved by a bats test become
  `scripts/check` checks, so they keep a breach that bites (R38); the
  breach that proved only a test of `check-helper-imports.sh` goes. Not
  chosen: dropping both rules; keeping their bats files.
- With the bats files go the only tests of this task's Bash requirements
  (R1, R6 to R18) and of many earlier specs' scripts and Makefile
  requirements: their `Covers:` markers go too, and vibes'
  `check-requirements --all` would report them uncovered. Those
  requirements are checked only by the runs at the finish and by use.
- Unattended decision: the base and branch changes join `python mutation
  tests`' base (the merge base with `master`) with the gate's changed
  files (staged, unstaged, new and not ignored), erring towards
  including. Not chosen: committed changes only; `master`'s tip.
- Unattended decision: a changed header reaches the programs whose units
  included it in the gate's last build, as `scripts/test-one` finds them,
  and every program when there are no lists. A stale list still finds a
  newly included header, since its includer changed too. Not chosen:
  every header in a program's include folders; the unit records.
- Unattended decision: a change to the check's own step scripts reaches
  every program (R4), so a branch that changes how programs are mutated
  or scored exercises that change in its own audit. Not chosen: leaving
  them to the bats tests alone.
- Unattended decision: test data of a bundle reaches every program of
  that bundle and every program that compiles one of its sources (R2),
  since the store keeps only a digest of each program's recorded
  inputs, not their paths. Not chosen: per test folder; every program.
- Unattended decision: a `Makefile` change reaches every program (R4),
  as it holds every program's sources, flags and arguments. A branch that
  changes the `Makefile` costs what an audit costs today. Not chosen:
  comparing each program's build commands at the base and the branch.
  Now: mutation-scope-narrow R1.
- Unattended decision: with no base every program is taken up (R6);
  on `master` only uncommitted changes count, and `scripts/mutation`
  covers the whole tree. Not chosen: failing the check; taking up every
  program on `master`.
- Unattended decision: `MUTATION_PROGRAMS` overrides the scope (R8), as
  it is set by hand to name the programs wanted. Not chosen: taking up
  only the changed programs it names.
- Unattended decision: one count line for the left-out programs, before
  the `built` line, in the plain style of audit-unknown-inputs' lines, and
  the zero lines when none changed (R11, R12). Not chosen: a line per
  left-out program; no lines when none changed.
- Unattended decision: the command is `scripts/mutation`, beside
  `scripts/audit`, with no argument, at the audit's lower priority. Not
  chosen: a `make` target; `scripts/audit --only`; the default priority.
- As before this task, an audit whose changes reach no program passes C
  mutation without mutating, the risk test-scaffolding's 2026-11-10
  decision named; `scripts/mutation` is the whole-tree check (R21).

## Open questions

None. (Which of the audit's earlier work `scripts/mutation` must do
first, for R17, is left to the design to find by reading the check's
steps.)

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-12 | Summary, Scope, R24, R25, Interfaces, Constraints, Assumptions | Python mutation testing is removed: the audit's `python mutation tests` check, its code and mutmut's config; the package and step kind stay unused until the next image change; earlier specs and designs get `Now:` lines | The user's explicit decision, overriding "no check removed" for this check: the Python is build and gate tooling, not the OS |
| 2026-12-12 | Summary, Scope, R26, R27, Interfaces, Constraints, Assumptions | The audit's `shell coverage` check is removed, with its kcov run, merge, summary script and report; kcov, the `coverage` step kind and folder stay unused; earlier specs get `Now:` lines | The user's explicit decision, overriding "no check removed" for this check: 942 to 1,416 s an audit measuring tooling's coverage, while the same bats tests run in `scripts/check --all` |
| 2026-12-12 | Scope, R18, R24, R26, R27, Assumptions | kcov goes entirely (its image stage, test, the `coverage` step kind and folder, the editorconfig section); mutmut's package and step kind go in the same image change, offline by the pinned file's `# via` lines, or stay where that can't be shown; R18's folders lose `coverage/`; R27 adds test-scaffolding R21, R22, Q4 and two-instances R26 and its design | The user's decision to remove kcov now, accepting one image rebuild |
| 2026-12-12 | Scope, R18, R24, R26, R27, Assumptions | The image change, the unused step kinds and `coverage/` folder, `tools.bats`' kcov case and the kcov comments move to a later task (follow-ups 9 and 3); R24's and R26's acceptance narrow to the audit and `pyproject.toml`; R18 and R27 back to before the previous row | The user's decision to move the dev image change out of this task |
| 2026-12-12 | Summary, Scope, R28 to R35, Q3, Interfaces, Assumptions | Bats files run only for infrastructure changes: the commit run by its changed files, `--all` and the audit's gate step by the branch changes; content bats files by their own content; every bats file with no base or on `master` | The user's decision to fold in follow-up 10: "I don't want any vibe to ever run that bats shit ever again unless we are doing specifically infra work" |
| 2026-12-13 | Summary, Scope, R28 to R35 (removed), R36 to R40, Q3 (removed), Interfaces, Constraints, Assumptions, R5, Q1 | Every bats test outside `docker/` and what runs them go: the gate's `shell tests` and `sandbox`, the audit's `build outputs` and `amd64 tools`, `scripts/test-one`'s bats forms; R37 records what they verified; R38 keeps every line rule's breach biting; R5's and Q1's examples no longer name bats files | The user's explicit decision: bats tests the shell scripts, not the OS ("nuke that shit"); asked, they chose all bats |
| 2026-12-13 | Constraints | Comments under `src/` that name a removed bats file may change (R39) | rebuild review: R39 and the constraint disagreed |
| 2026-12-13 | R18, R24, R26, R36 | Each gains a `Now:` line naming lint-test-caches. | lint-test-caches R24. |
| 2026-12-13 | R4, Assumptions | R4 and the Assumption that a `Makefile` change reaches every program gain a `Now:` line naming mutation-scope-narrow R1. | mutation-scope-narrow R8. |
| 2026-12-13 | Definitions, R1, R2, R3, R4, R5, Q2 | Paths moved by source-layout. | source-layout R14, R38. |
| 2026-12-21 | R19, R20, R21 | Each gains a `Now:` line naming mutation-on-request: the audit runs no mutation tests. | mutation-on-request R1. |
