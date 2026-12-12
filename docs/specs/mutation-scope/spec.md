# Spec: mutation-scope

## Summary

The audit's `c mutation tests` check mutates every C test program (261
today) on every audit. This task has it take up only the programs whose
inputs the branch changed against its base, and moves the whole-tree run
to a new command the user starts by hand, `scripts/mutation`, with the
same reuse, score minimum and result lines. The audit's `python mutation
tests` check, which already takes only the changed modules, stays as it
is. Whoever runs the audit uses the result: vibes' audit, which runs
`scripts/audit` and needs no change, and developers.

Evidence (`.vibes/ideas/mutation-scope-middle-ground.md`): follow-up 1's
audit spent 2,242 of 4,022 s in `c mutation tests`; follow-up 2's first
audit, after a store trim, 8,409 of 11,039 s, and audit A 16,915 s.
Without whole-tree C mutation an audit takes about 30 to 35 minutes.

The user's standing rule is that no check is removed. The user chose this
task (2026-12-12, "the middle ground"): whole-tree C mutation moves to
`scripts/mutation`, and isn't removed.

## Scope

**In scope:**

- The `c mutation tests` check in `scripts/audit`, the new
  `scripts/mutation`, the Makefile where they need it, and their tests
  under `tests/scripts/`; the design's new pieces for them (a scope tool
  under `tools/` with its tests, a file holding R4's settings and step
  scripts) and the gate's boundary rules for those pieces.
- The README, `docs/README.md`, and the `Now:` lines and change log rows
  R23 gives earlier specs.

**Out of scope:**

- `python mutation tests`, and every other audit check.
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
  diffs against.
- **Branch change:** a path that differs between the base and the
  working tree: changed in a commit since the base, staged, unstaged, or
  new and not ignored. An added, modified or deleted path counts, and a
  rename counts as both its old and its new path.
- **Changed program:** a program that R3 to R5 say a branch change
  reaches. Every other program is **left out**.
- **Test bundle folder:** a folder `tests/<name>/` where `src/<name>/` is
  a bundle, such as `tests/org.solibre.init/`.
- **Taken up:** gate-speed-3 R35's `<m>`: the programs the check builds or
  reuses and mutates or keeps.

## Requirements

### Which programs the audit takes up

- **R1:** The audit's `c mutation tests` takes up only the changed
  programs, in the listing's order. No step plans, builds, records or
  mutates a left-out program. Acceptance: on a branch whose only change
  is `tests/org.solibre.init/core/test_path.c`, the check takes up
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
    `src/<name>/` or `tests/<name>/` of a bundle it compiles a source
    of, other
    than a C or C++ source or header, a `.bats`, `.py` or `.md` file, or
    a file under a `docs/` folder;
  - a deleted or renamed-away C or C++ source or header in a folder that
    holds one of its sources, or that one of its `-I` flags names.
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
  for a file in `tests/<display bundle>/references/`.
- **R4:** Every program is changed when a branch change is: the
  `Makefile`, `mull.yml`, `scripts/mull_score.py`, the equivalent-mutant
  list (`tests/org.solibre.init/equivalent-mutants.txt`), the
  `Dockerfile` or any file under `docker/` or `vendor/`; a change to the
  value of `MUTATION_MIN`, `MULL_TIMEOUT_MS`, `MULL_CC`, `MULL_CXX` or
  `EQUIVALENT_MUTANTS`; or a change to the text of any of the scripts
  the check's steps run (`MULL_KEY`, `MULL_PROGRAM`, `PLAN_BUILDS`,
  `MULL_SCORE`, `PRINT_PROGRAMS`). These values and scripts are compared
  wherever the design puts them, in `scripts/audit` or a file it shares
  with `scripts/mutation`; any other change to that file doesn't count,
  and neither does a change only to comment or blank lines, in those
  scripts' text included.
- **R5:** No other branch change makes a program changed. Acceptance: a
  branch that changes only `README.md`, `tests/scripts/audit.bats`,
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

### Documents

- **R19:** The README's "The audit's mutation check" bullet says that the
  check takes up only the programs whose inputs the branch changed
  against `master`, names R11's line, and says `scripts/mutation` runs
  the check over every program by hand, with the same reuse, minimum and
  result lines: whole-tree C mutation moved there and wasn't removed.
- **R20:** `scripts/audit`'s opening comment says it mutation-tests the C
  test programs the branch changed, and that `scripts/mutation` mutates
  them all. `scripts/mutation`'s opening comment says what it runs and
  that the audit runs only the changed programs.
- **R21:** The README's audit paragraph (after its `gate` step sentence)
  names `scripts/mutation` and when to run it: before merging a task the
  audit took up few programs for, or to check the whole tree. The store's
  cap bullet names `scripts/mutation` among what trims the store, and the
  sentence that `scripts/check --all` runs every check "as the audit
  does" adds that the audit's C mutation takes up only changed programs.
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
  `scripts/audit` is unchanged.

## Quality requirements

Each is measured once, at the finish, on the M4, warm, after a passing
`scripts/mutation` run on the base.

- **Q1:** On an audit of a branch whose changes reach no program, such as
  one that changes only a bats file, `c mutation tests` takes at most
  180 s (baseline: follow-up 1's audit, 2,242 s).
- **Q2:** On an audit of a branch that changes only
  `tests/org.solibre.init/core/test_path.c`, `c mutation tests` takes at
  most 240 s more than its `mutating core/test_path` time line, and its
  R11 line is `left out <t - 1> of <t> programs` (baseline: audit A,
  16,915 s).

## Constraints

- No check is removed: whole-tree C mutation stays, in
  `scripts/mutation` (the user's decision, Summary); every other audit
  check runs as before.
- Bash for `scripts/mutation`, sharing the check's code with
  `scripts/audit` rather than copying it (the gate's `duplication` check);
  tests in `tests/scripts/` naming `Covers: mutation-scope R<n>`.
- The store is only added to, and this task adds nothing to it (ADR
  0006). Steps stay in the checkout's instance, sandboxed per step (ADR
  0007).
- Vendor sources stay unmodified, nothing under `src/` changes, and the
  vibes plugin isn't changed.

## Assumptions

- The user's decision (2026-12-12): the audit's C mutation takes up the
  changed programs only, and the whole tree moves to a command run by
  hand. Not chosen: the whole tree in every audit, as today.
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
