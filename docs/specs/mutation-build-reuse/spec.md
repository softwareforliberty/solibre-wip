# Spec: mutation-build-reuse

## Summary

The audit's `c mutation tests` check builds every C test program again on
every audit, even when nothing it is built from changed. This task has it
take a program whose build inputs are unchanged from the store instead,
so an audit of an unchanged or slightly changed tree spends far less time
in that check. Whoever runs the audit uses the result: vibes' audit and
developers running `scripts/audit`.

Evidence, from 2026-12-12 (`.vibes/ideas/inputs-recorder-seccomp-tracer.md`,
"Measured"): in an audit that reused the pass records of 245 of 261
programs, those 245 took 1,732 s of the check's 2,242 s, about 1,100 s of
it building (a render test 17 to 19 s, a display-core test about 7 s, a
core test about 1 s, the same on every repeat). The work folder of the
mutation step (`/os/build/obj/tests/mull`) is emptied before each program
(two-instances R27), so make builds every unit of the program, and each
unit's store `compile` preprocesses it to learn its key before finding the
object (`tools/store/units.py`); the link then finds the program
(`tools/store/programs.py`).

## Scope

**In scope:**

- The mutation step's build in `scripts/audit` (`MULL_PROGRAM`), the
  Makefile's test program rules where the step needs them, `tools/store`
  where reuse needs it, their tests under `tests/scripts/` and
  `tools/store/tests/`, the README, `docs/README.md` and `GLOSSARY.md`.
- A second entry point of the inputs recorder, a library module that
  `tools/store` uses to trace a unit's preprocessing, with its tests in
  `tools/inputtrace/tests/`; the recorder's command line and output stay as
  they are.
- The gate's line rules for that boundary (`scripts/check`,
  `scripts/check-lines.sh`, a breach patch and `check_lines.bats`): the
  rule that only the audit runs the recorder gains one named allowance,
  for that module's import in the store, and a new rule keeps the
  recorder from importing the store. No rule is dropped or widened for
  any other file.
- A decision record (`docs/adr/`) and gate-speed-3's design, whose entry
  points and boundary rules R15 amends.
- The audit's checks that run the gate's test programs (`udev tests as
  display`, `device folder tests`, `process helper tests`): R16 makes the
  programs they run again from the store first.

**Out of scope:**

- The gate's builds of test programs, which keep their work folder and
  build as today. R16's step only finds or rebuilds, through the store,
  the programs those checks run; it changes no rule of the gate's build.
- The recorder's tracing of the programs' runs (gate-speed-3 R27, about
  330 s an audit) and the programs' own runs; a cheaper recorder stays an
  idea (`.vibes/ideas/inputs-recorder-seccomp-tracer.md`).
- Mull's runs, the scorer, the pass key (gate-speed-3 R12) and the store's
  trim policy (gate-speed-3 R33, R34).

## Definitions

- **Program:** a C test program the check takes up (gate-speed-3 R35's
  `<m>`), built with Clang and Mull's plugin for its own Mull config.
- **Build inputs:** everything a program's build reads or is decided by:
  - for each of its units: the source's content; the content of every
    header and other file its compile read, generated, vendor and system
    headers included; the compile command; the compiler's identity; and
    the check's key text for the program (`TEST_CC_KEY`: its Mull config,
    `includePaths` included, `mull-runner --version` and the plugin's
    hash);
  - the list of its units, which the Makefile gives;
  - the link command, the content of each library it links and the
    linker's identity.
- **Reused build:** a program the step takes from the store, compiling,
  preprocessing and linking nothing for it (R1). Running a tool only to
  learn its identity, such as `clang-18 --version`, is allowed.
- **Program kind:** a program's folder under `TEST_OBJ`, the part of its name
  before `/test_`, such as `display-core`, whose units share their
  compile flags.
- **Built:** a program the step builds as today, each unit and the link
  through the store, so a unit whose own inputs are unchanged is still
  found, not compiled.

## Requirements

### Reusing a build

- **R1:** When every build input of a program is the same as those of a
  build of it the store holds, made by an earlier audit in any checkout
  (the user's Q3), the step reuses that build and then records the program's inputs,
  looks up its pass record and, on a miss, mutates it, as today.
  Acceptance: an audit of an unchanged tree, after an audit of it in this
  or another checkout, compiles, preprocesses and links nothing in any
  mutation step.
- **R2:** A program any of whose build inputs differ is built. Acceptance:
  after an audit, each of these alone has the next audit build the
  programs it touches and reuse every other: a changed source; a changed
  header one of a program's units includes, a vendor or system header
  included; a changed compile flag of the program kind; a source added to or
  removed from a program in the Makefile; a changed library a program
  links; a new compiler, linker, `mull-runner` or plugin; a changed
  `mull.yml`; a program's Mull source list (its `includePaths`) changed.
- **R3:** Build inputs are compared by content, never by file times. A
  file changed with its time set back, or touched without change, gives
  R2's and R1's results by its content alone.
- **R4:** A file whose appearance would change what a unit's compile
  reads, such as a header added earlier on its include path than the one
  it read, or where its compile looked for a header and found none, makes
  the program built.
- **R5:** A reused build is the same bytes a build would make, so the pass
  key (gate-speed-3 R12) is computed from the program as today and the
  pass records written before this task still match. Acceptance: the
  first audit after this task, on a tree a passing audit before it
  covered, reuses those programs' pass records.
- **R6:** Objects built for one program's Mull config are never part of a
  reused build of a program with another, as today (`TEST_CC_KEY`).
- **R7:** Every program goes through R1 or R2, those whose inputs are
  unknown (gate-speed-3 R28) and those then mutated included, and the
  files the program's run needs that the build makes, such as the
  reference images (`_references`), are made as today.

### Failures and the store

- **R8:** A build that fails, or an audit interrupted during it, leaves
  nothing a later audit reuses; the next audit builds that program. A
  build that succeeds leaves what R1 needs for the next audit.
- **R9:** When the store no longer holds what R1 would reuse, such as
  after a trim, or that entry can't be read (missing, partial or
  unreadable), the program is built, and that alone
  never fails the check.
- **R10:** A reused build marks the store entries it uses as used, as a
  build does (shared-store R35).
- **R11:** Two audits that build or reuse the same program at once, in
  two checkouts, each get the whole program; neither reads what the other
  hasn't finished writing.

### What the check shows

- **R12:** For each reused build the step writes
  `not building <program>: unchanged since it was built` on stderr.
- **R13:** The check's result lines gain
  `built <b> of <m> programs, the rest unchanged since they were built`,
  `<b>` being every program the step tried to build, whether or not the
  build succeeded, R9's included, and `<m>` gate-speed-3 R35's, `0`
  included, just before audit-unknown-inputs R1's lines, printed whenever
  R35's line is. Every other result line and its order stay as
  before; R35's line stays the last.
  Now: mutation-scope R11.

### Documents

- **R14:** The README's "The audit's mutation check" bullet adds that a
  program whose build inputs are unchanged is taken from the store, not
  built again, in any checkout, and names R13's line. `GLOSSARY.md`'s
  Store names any kind of entry this task adds.
- **R15:** `docs/README.md`'s Specs list gains `mutation-build-reuse`.
  gate-speed-3 R27 ("after building the program") gains the line
  `Now: mutation-build-reuse R1.`, its Interfaces bullet on
  `scripts/audit` has its `Now:` line become
  `Now: audit-unknown-inputs R1, R5; mutation-build-reuse R13.`, and
  gate-speed-3 gains one change log row for both. gate-speed-3's design
  names the recorder's library entry point in its Inputs recorder entry
  points and its `inputs-entry` boundary rule, with a change log row.
  `docs/README.md`'s Decisions list gains this task's decision record.
- **R16:** Before the audit's `udev tests as display`, `device folder
  tests` and `process helper tests` run the gate's test programs, a make
  step makes those programs again with `make -s _c-test-programs
  PRUNE_BEFORE_BUILD= TEST_PROGRAMS=<the programs>`, which takes them
  from the store or rebuilds them, marks them used and prunes nothing. A
  gate that a full-run pass skipped leaves the gate folder's program links
  as they were, and a trim can leave them naming removed entries. When the
  make step fails, the check fails and runs no program.

## Interfaces

- stderr of the mutation step: `not building <program>: unchanged since
  it was built` (R12).
- stderr of the audit, when the plan step fails: `could not plan the
  builds; building every program` (R9). The step's time lines, `start:
  planning builds` and `ok: planning builds (<n> s)`, are in the audit's
  log, as the other steps' are.
- stderr of the store's compile, when a unit can't be traced: `store: no
  unit record for <unit>: <reason>`. The unit is compiled as before and
  nothing is recorded (R9).
- The end of `c mutation tests`' result lines:

  ```text
  built <b> of <m> programs, the rest unchanged since they were built
  inputs unknown: <program>: <reason>
  ...
  inputs unknown for <k> of <m> programs
  reused <n> of <m> programs, unchanged since they passed
  ```

No command-line option, environment variable or exit status changes.

## Quality requirements

Each is measured once, at the finish, on the M4, warm, on an audit of an
unchanged tree after a passing audit made with this task, against the
baseline: the 2026-12-12 audit of `254cd3f0`'s parent tree, whose check
took 2,242 s with 13 programs of unknown inputs mutated.

- **Q1:** The `c mutation tests` check takes at most 1,400 s (baseline
  2,242 s).
- **Q2:** The programs whose pass records were reused take at most 800 s
  in all, the sum of their `mutating <program>` time lines (baseline
  about 1,732 s), and R13's line shows `built 0 of <m>`.

## Constraints

- No check is removed or loosened: a program whose sources, flags, tests,
  data inputs, config or scorer changed is still built and mutated, and a
  mutation result is never reused for code it didn't test.
- The store is only added to: no existing key, record, folder or layout
  changes or is removed, and the trim keeps its policy (ADR 0006).
- One shared store volume and one instance per checkout; steps stay in
  their instance's container, sandboxed per step (ADR 0007). Nothing
  creates a container or volume.
- Bash in `scripts/audit`, Python 3 in `tools/store`, to their guides;
  tests in `tests/scripts/` and `tools/store/tests/`, each naming
  `Covers: mutation-build-reuse R<n>`.
- Vendor sources stay unmodified, nothing under `src/` changes, and the
  vibes plugin isn't changed.

## Assumptions

- The cause in the Summary was checked by reading `scripts/audit`
  (`MULL_PROGRAM`, `mutate_program`'s `instance::empty mutants`), the
  Makefile's test program rules and `tools/store`. The program kind's `.flags`
  file, rewritten when `TEST_CC_KEY` changes, adds nothing to it, as the
  work folder starts empty for every program anyway.
- The store's programs are written once and never changed (ADR 0006), so a
  program taken from it is the bytes its build made.
- The first audit after this task builds every program once, finding each
  unit and link in the store, and leaves what R1 needs; only the audit
  after that shows Q1 and Q2.
- Q1's 1,400 s and Q2's 800 s come from the baseline less its ~1,100 s of
  building, with about 0.5 s a program left for the reuse itself; the
  recorder's ~330 s and the programs' runs stay (Out of scope).
- test-scaffolding R29's same-lines rule covers each program's result
  lines, which stay as before. Like R35's count, R13's line is the same in
  two runs only when they build the same programs: the first audit after
  this task, or after a trim, builds programs the next reuses. Not chosen:
  amending test-scaffolding R29.
- The user's decision (Q3, 2026-12-12): reused builds are shared across
  checkouts through the store, as the pass records are (R1), so an audit
  in a new checkout or child worktree reuses builds any audit made. Not
  chosen: only within one checkout instance's work volume.
- The user's decision (Q4, 2026-12-12): reuse is reported by R12's stderr
  line and R13's result line, before the `inputs unknown:` lines. Not
  chosen: the stderr line only; neither.
- The user's decision (Q5, 2026-12-12): the targets are Q1's 1,400 s for
  the check and Q2's 800 s for the reused programs. Not chosen: other
  targets; a tighter one needs the cheaper recorder, out of scope.
- The user's decision (2026-12-12): the first audit after an image change,
  or after editing a header that many units include, builds slower than
  today, once, and the user accepts that. Each distinct unit it
  rebuilds has its preprocessing traced once to make a record (ADR 0012).
  For an image change, the estimate is about 1,500 s of traced
  preprocessing, or about 400 s of wall time with the build's four
  parallel jobs, against today's ~1,100 s of building on every audit. The
  estimate assumes about four programs a kind and the recorder's worst
  measured slowdown, 5.4 times, and is measured at the finish. Not chosen:
  building the seccomp-filtered recorder first (an idea, out of scope); not tracing
  on a mass miss, which would leave such units unrecorded and so built on
  every audit.
- Unattended decision: audit 1's `udev tests as display` failed because
  the gate folder's links named entries a trim had removed, while the
  gate was skipped as already passed. The checks that run the gate's
  programs make them again first (R16). Not chosen: leaving the checks to
  fail after a trim; rebuilding the gate folder in the gate step even when
  it is skipped.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-12 | Scope, R15 | Scope gains the recorder's library entry point, the gate's line rules for it, a decision record and gate-speed-3's design; R15 amends gate-speed-3's design and adds the record to `docs/README.md`'s Decisions | architecture-reviewer 1, 2 and project-docs-reviewer 1, 2 (design-1): the design traces units' preprocessing with the recorder |
| 2026-12-12 | Assumptions | New assumption: the first audit after an image change, or after a widely included header changes, builds slower once (estimated ~1,500 s traced, ~400 s wall with four jobs) | architecture-reviewer 2 (design-2): so the user can accept the once-per-image cost or ask for the cheaper recorder first |
| 2026-12-12 | Assumptions | The once-per-image cost is now the user's decision, accepted | The user accepted it |
| 2026-12-12 | Interfaces | Names the plan step's failure line and time lines, and the store's no-record line | spec-reviewer 3 (rebuild-1): the code printed them and the spec did not describe them |
| 2026-12-12 | Scope, Out of scope, R16, Assumptions | New R16: the checks that run the gate's programs make them again from the store first; Scope and Out of scope name it; an unattended decision records the options not chosen | The first audit: `udev tests as display` found dangling program links after a trim; spec-reviewer 1 (rebuild-3) found the code did what the spec did not describe |
| 2026-12-12 | R13 | R13 gains `Now: mutation-scope R11.` (`left out <l> of <t> programs, unchanged on this branch` comes just before the `built` line) | mutation-scope R23 |
| 2026-12-13 | Scope, Constraints | Paths moved by source-layout. | source-layout R14. |
