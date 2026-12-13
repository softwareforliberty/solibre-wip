# Design: mutation-scope-narrow

## Kind of software

Scripts, make and a small tool, as mutation-scope's design: Bash glue in
`scripts/audit` and `scripts/check`, make for what the `Makefile` knows,
and the comparison in the scope tool's Python, a pure core with a thin
command line around it. The architecture README's page alone applies.

## Approach

**The Makefile (R1 to R6).** When the `Makefile` is an `M` branch
change, the host runs a describe step before the scope step: a
`read-only` step (the repository and build tree read-only, offline,
`/tmp` its own), given the base's `Makefile` (`git show
<base>:Makefile`) on stdin. It makes a view of the checkout in its
`/tmp`, every top-level entry of `/os` linked but the `Makefile`, and
describes every program twice in it: once with the base's `Makefile` in
place, once with the branch's, each from an empty scratch build folder
at the same path, with the settings `PLAN_BUILDS`' make uses (Mull's
compilers, `TEST_OBJ` under the scratch folder, `PRUNE_BEFORE_BUILD=`,
`TEST_CC_KEY=`, a fixed `TESTDIR`). Both sides see the same paths and
the same files, and a recipe's `$(MAKE)` reaches the side's own
`Makefile`, so a difference is the `Makefile`'s alone. It prints the
two descriptions, as a tar, and the host passes them to the scope step
with the changes. The scope tool compares the two and takes up the
programs whose description differs.

The description is made by a make file of its own,
`scripts/mutation-describe.mk`, given after the side's `Makefile` (`make
-f Makefile -f scripts/mutation-describe.mk`), so both sides are
described by the same, the branch's, text. It reads only functions and
variables the program and unit rules themselves read, moved where needed
into ones both read, as mutation-scope's design did for the generators'
inputs, and stops with make's `$(error)` when a side lacks one (R3). For
a program it prints its sources, its units' compile commands, its link
command and its kind's flags text (the same functions `_print-test-builds`
uses), its prerequisites, and for each prerequisite under the build tree
and for `_references`, the mutation step's other goal, the output of
`make --dry-run --always-make <target>`: the commands that would make it
from nothing, then the path and SHA-256 of each file that dry run wrote
under the scratch folder. Make still expands a recipe under `--dry-run`,
so its `$(file >$@.new,...)` writes run: that is how the content of
`native-cxx.cfg` (`NATIVE_CXX_CFG`), the meson files and the other
settings files reaches the description, which their recipes' printed
text (`$(INSTALL_NEW)`) alone would not show.

What runs under those dry runs, and why it is safe:

- `$(file)` writes and the remake of the included `$(PATHS_MK)` write
  only under `OBJ`, the scratch folder in the step's `/tmp`.
- Parse-time `$(shell)` calls only read (the checkout suffix, the gate
  folder, tool versions, `uname`, `basename`).
- A recipe line with a literal `$(MAKE)`, or `+`, runs even under
  `--dry-run`. Today none is on a program's prerequisite chain:
  `RECURSE` and `target_build`'s `dry_run` keep theirs to printing, and
  the literal ones are on `_c-tests` and `_test-one`, which no program
  needs. Nothing enforces that, so the step does: it is `read-only`, and
  a real build started by such a line fails at its first write outside
  `/tmp`, which fails the side's make and gives R3 (every program), not
  a wrong scope.

**The quick checks (R9 to R11).** The four check lines move from
`audit_checks` to `scripts/check`'s main, unchanged in name, command and
settings, as background checks so they overlap the others.

Alternatives not chosen:

- Diffing the `Makefile`'s hunks against the rules each program uses:
  make has no map from lines to the rules and programs they reach.
- Comparing `_print-test-builds` alone: it misses generated files and
  native libraries, and its prerequisites build them.
- Describing with a goal in the `Makefile`: the base's goal and the
  branch's could differ in what they print, and a base without it could
  never be compared. One file, the branch's, describes both sides.
- Checking out the base's whole tree: slow, and shows every branch
  change again, not only the `Makefile`'s.
- The four quick checks in `--all` only: found at a batch's end, not at
  the commit (spec Assumptions).

## Components

### Description file (`scripts/mutation-describe.mk`)

- **Job:** `_print-build-descriptions`: one build description per program
  of `TEST_PROGRAMS`, as lines `program <p>`, `own <p> <text>`, `needs <p>
  <target>`, `made <target> <text>` and `wrote <target> <path>
  <sha256>`, each target's `made` and `wrote` lines once. Fails
  with `$(error)` naming the first function or variable the `Makefile`
  doesn't define.
- **Depends on:** the `Makefile` it follows: `TEST_PROGRAMS`,
  `test_sources`, `test_subject`, `test_kind`, `test_units`,
  `test_unit_command`, `test_program_link`, `test_flags`, `OBJ`,
  `TEST_OBJ`, and the two new ones below.
- **Interface:** `make -C <view> -s -f Makefile -f
  /os/scripts/mutation-describe.mk _print-build-descriptions OBJ=<scratch>`
  with the Approach's settings, after `_paths` in the same scratch
  folder.
- **Entry points:** the file, named only by `scripts/audit`'s describe
  step (`mutation-describe-entry`).

### Makefile

- **Job:** as before, with the unit rule's prerequisites in two names the
  rule and the description file both read: `unit_prereqs`, a unit's
  normal prerequisites (`unit_deps` becomes `$(call unit_prereqs,$*)`),
  and `UNIT_ORDER_DEPS`, its order-only ones (the generated protocol
  headers). Nothing it builds changes.
- **Entry points:** the goals and variables named here.

### Scope step and selector (`scripts/audit`)

- **Job:** R1 to R6 on the host and in the step.
- **Interface:**
  - `DESCRIBE_PROGRAMS`, the describe step's script: the base's
    `Makefile` on stdin; makes the view and, base first, each side's
    description; prints a tar of `base.desc` and `branch.desc`, its make
    output going to stderr; fails when either side's make fails.
  - `describe_step <base>`: `git show <base>:Makefile` (its failure
    fails the check, R5) into a `read-only` step running
    `DESCRIBE_PROGRAMS` with `MULL_CC` and `MULL_CXX` as arguments.
  - `scope_input <base>`: prints the scope step's input, a tar holding
    `changes` (`branch_changes`' NUL pairs, as before) and, when the
    `Makefile` is an `M` change and `describe_step` passed, the two
    descriptions. Made without the host tar's own metadata, as
    Instance's tracked tar is. A failed describe step leaves them out
    (R3).
  - `branch_changes`: as before, its comment-only rule for
    `scripts/mutation-steps.sh` now also for
    `scripts/mutation-describe.mk` (R4).
  - `SCOPE_PROGRAMS`: unpacks the tar, makes the inputs as before, and
    passes `--descriptions <base> <branch>` to the tool when the tar
    holds them.
  - `scope_step`: as before, with the tar on stdin.
  - `changed_programs`: `scope_base`, `scope_input`, `scope_step`; the
    tool's `#` line goes into `scope_lines` before R11's line.
- **Entry points:** as before.

### Scope tool (`tools/mutationscope/`)

- **Job:** as before, and R1 to R3's comparison.
- **Interface:**
  - core `scope.py`: `_EVERY_PATHS` loses `Makefile` and gains
    `scripts/mutation-describe.mk`; `changed_programs` gains
    `described: Collection[str]`, the programs a Makefile change reaches,
    which are changed; new `differing(base, branch) -> frozenset[str]`
    over two `Mapping[str, Description]`: the programs of `branch`
    whose description `base` lacks or holds otherwise.
  - edge `descriptions.py`: `parse(text) -> dict[str, Description]`,
    each program's `own` and `needs` lines with the `made` and `wrote`
    lines of each target it needs; a malformed line, or an `own` or `needs` line
    before its `program` line, raises the cli's `InputError`.
  - edge `cli.py`: `--descriptions <base file> <branch file>`, optional.
    With a Makefile change among the changes: with it, `described` is
    `differing`, and the last output line is `# the Makefile's change
    reaches <n> of <t> programs`; without it, `Makefile` joins `every`,
    and the last line is `# could not compare the programs' build
    descriptions: every program taken up`. With no Makefile change,
    `described` is empty and there is no `#` line.
- **Entry points:** as before; `Description` joins the package's exports
  for the tests.

### Gate (`scripts/check`)

- **Job:** gains `background 'duplication' dev jscpd .`, `background
  'c complexity' ...`, `background 'python complexity' ...` and
  `background 'python dead code' dev "${VENV}/vulture"`, with the audit's
  arguments, in every mode (R9); the opening comment names them (R11);
  the `mutation-describe-entry` rule.

### Audit's checks (`scripts/audit`)

- **Job:** `audit_checks` loses the four lines; the opening comment says
  the gate step runs them (R10, R11).

## Boundary types

- **Description:** a program's build description as the core compares
  it: a tuple of its `own` lines, its `needs` lines and, for each target
  it needs, that target's `made` and `wrote` lines, in the goal's order. Made by
  `descriptions.parse`; paths stay as make printed them, since both sides
  share one view and one scratch folder.
- **The tool's output:** a changed program a line, then at most one line
  starting `# `, the scope line, which no program name can start with.

## Flows

- **A branch with a Makefile change (R1 to R3, R5):** `changed_programs`
  finds the base; `describe_step`, for each side, base first, empties
  the scratch folder, links the side's `Makefile` into the view, runs
  `_paths` and `_print-build-descriptions`; `scope_input` packs the
  changes and the descriptions; the scope step makes the inputs, and the
  tool reads both, reaches the changed programs and prints them and R2's
  line, or R3's when the describe step failed. The audit keeps the programs, adds the line and goes on as
  before.
- **No Makefile change, no base, `MUTATION_PROGRAMS`, `scripts/mutation`
  (R6):** as before; the step makes no description.
- **The quick checks (R9, R10):** each `scripts/check` run starts them
  with the other background checks and waits for them in
  `finish_background`; the audit's gate step runs them in `--all`, or is
  skipped on a full-run pass.

## State and concurrency

- The base's `Makefile`, the view and the scratch folder live in the
  describe step's `/tmp`, and the descriptions in the run's
  `CLEANUP_DIR` and the scope step's `/tmp`; none outlives the run. The two
  sides run one after the other in one scratch folder.

## Errors

- A failed describe step (a side's make, a missing name, a write
  outside `/tmp`): R3, every program, never a failed check; its output
  is kept with the check's and shown only when the check fails.
- git's failure reading the base's `Makefile`: the check fails with
  git's message (R5).
- A malformed description: the tool exits 2 and the check fails, as for
  malformed inputs today.

## Dependencies

None new.

## Testing

- **Core and edge:** pytest in `tools/mutationscope/tests/`: `differing` (same,
  an `own` line changed, a `made` line of a needed target changed, only
  a `wrote` digest of a needed target changed, a target another program
  needs changed, a program new at the branch),
  `changed_programs` with `described`, `Makefile` no longer in the every
  list and `scripts/mutation-describe.mk` in it, `descriptions.parse` and
  its errors, and the cli's two `#` lines.
- **By hand (no bats, spec Constraints):** on a throwaway commit over this
  task's head, in the checkout's instance, `source scripts/audit`,
  `start_run run --audit`, then `scope_input <that head> | scope_step`,
  timed: a `Makefile` comment gives no program and R2's line with `<n>`
  0 (Q1) within 120 s (Q2); a `CXX_ALSO_<kind>` source added gives that
  kind's programs; a `NATIVE_CXX_CFG` change gives every C++ program and
  no C program; a base `Makefile` without `unit_prereqs` gives R3's
  line; a prerequisite recipe given a literal `$(MAKE)` line gives R3's
  line, the step's write refused. The quick checks: `scripts/check --only <name>` for each, and a
  commit run's time lines for Q3.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Description file, Makefile, Scope step and selector, Scope tool |
| R2 | Scope tool, Scope step and selector |
| R3 | Description file, Scope step and selector, Scope tool |
| R4 | Scope tool, Scope step and selector (`branch_changes`) |
| R5 | Scope step and selector (`scope_input`) |
| R6 | Scope step and selector |
| R7 | README, `docs/README.md` |
| R8 | mutation-scope's spec |
| R9 | Gate |
| R10 | Audit's checks |
| R11 | Gate, Audit's checks, README |
| Q1 | Description file, Scope tool |
| Q2 | Scope step and selector, Description file |
| Q3 | Gate |

## Boundary rules

- `mutation-describe-entry`: no file but `scripts/audit` names
  `mutation-describe.mk` (docs and the file itself left out), so the
  `Makefile` never includes it and the description has one caller. A
  `scripts/check-lines.sh` rule run by `scripts/check`, with a breach in
  `scripts/breaches/`.
- mutation-scope's rules hold: `scope-core-pure` (the core's new
  `differing` imports nothing new) and `scope-entry` (the audit names
  only `python -m tools.mutationscope`).

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | Description file, Scope step and selector, Boundary rules | Each target's dry run is a make of its own, run in parallel by make's -j (about 20 targets, each a parse of the Makefile); a file a dry run wrote is attributed to a target by the `<path>.new` its commands name, and every other file left under OBJ is the lines of one more target every program needs, `_written`; the folders a recipe writes into are made first from `make -p -q`'s list of targets, since a dry run doesn't run the recipes that make them; paths.h is made alone first and the others leave paths.mk alone (`-o`); the `read-only` step kind sees the vendor folders read-only, which the native libraries' stamps read; the scope tool and its tests may name the description file's path | Built: one parse each in turn took over 6 minutes against Q2's 120 s; a dry run writes into folders only an order-only prerequisite's recipe makes; the stamps need `.get-version`; R4's list in the scope core names the path |
| 2026-12-13 | Testing | Paths moved by source-layout. | source-layout R14. |
