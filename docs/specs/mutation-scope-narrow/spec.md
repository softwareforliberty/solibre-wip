# Spec: mutation-scope-narrow

## Summary

Two follow-ups, joined by the user's choice:

- **Follow-up 13.** The audit's `c mutation tests` check takes up every
  program when the branch changes the `Makefile` (mutation-scope R4). The
  `Makefile` changed in about 245 commits since 1 November, so most audits
  mutate all 261 programs, about 70 minutes. This task has a `Makefile`
  change take up only the programs whose build description it changes
  (R1 to R6): the option mutation-scope recorded as not chosen.
- **Follow-up 5.** The audit's four sub-second checks, `duplication`,
  `c complexity`, `python complexity` and `python dead code`, also run in
  every `scripts/check` run, so their failures show at the commit, not
  hours later in the audit (R9 to R11).

Whoever runs the audit or the gate uses the result: vibes' audit and
gate, which run `scripts/audit` and `scripts/check` and need no change,
and developers.

## Scope

**In scope:**

- The audit's scope of `c mutation tests` (`scripts/audit`, the scope
  tool `tools/mutationscope/` and its tests, the Makefile and the design's
  new file for the description), and the gate's boundary rules for them.
- The four checks in `scripts/check` and `scripts/audit`.
- The README, and the `Now:` lines and change log row R8 gives
  mutation-scope's spec.

**Out of scope:**

- Every other rule of mutation-scope R2 to R9: a program's sources,
  headers, generated files and data, R4's other paths and settings, no
  base, `MUTATION_PROGRAMS`. A change to a make file the `Makefile`
  includes (`src/*/*/build.mk`, `src/*/*/xkeyboard-config.mk`) still counts
  as R2's data of its bundle.
- `scripts/mutation`, which takes up every program, as before.
- What happens to a program taken up (build reuse, inputs recording,
  pass records, scoring).
- Every other check of the gate and the audit. The vibes plugin.

## Definitions

Program, base, branch change, changed program and taken up are
mutation-scope's (its Definitions).

- **Build description:** what the `Makefile` says about making a program
  for the audit's mutation step, with Mull's compilers: its source list
  and the sources it mutates; each unit's compile command and its link
  command; the files its units and link depend on; and, for each of those
  a `Makefile` rule makes (a generated header or source, a native
  library, the reference images), every command make would run to make
  it from nothing and the content of every file the `Makefile` writes
  while making it (its `$(file)` outputs, such as the native C++
  runtime's config `native-cxx.cfg` and the native libraries' meson
  files). It is made with the settings the mutation step's make uses.
- **Makefile change:** a branch change whose path is `Makefile`.

## Requirements

### A Makefile change

- **R1:** A Makefile change no longer takes up every program by itself:
  `Makefile` leaves mutation-scope R4's list. It makes changed exactly
  the programs whose build description under the base's `Makefile`
  differs from the one under the branch's, both read over the branch's
  working tree, so nothing else the branch changed shows as a difference.
  A program the branch's `Makefile` describes and the base's doesn't is
  changed. Acceptance: on a branch whose only change is to the
  `Makefile`, the check takes up 0 programs when that change is a comment
  or a rule no program's description holds, such as the kernel's; and
  takes up exactly the programs whose source list it changes when it
  adds a source to one kind's sources (such as a `CXX_ALSO_<kind>`); a
  change to the native C++ runtime's config text (`NATIVE_CXX_CFG`)
  takes up every C++ program and no C program.
- **R2:** When the build descriptions are compared, the line `the
  Makefile's change reaches <n> of <t> programs` comes just before
  mutation-scope R11's `left out` line, `<n>` being the programs R1 makes
  changed, whether or not another change reaches them too, and `<t>`
  every program.
- **R3:** When a build description can't be made at the base or the
  branch, every program is changed, and the line `could not compare the
  programs' build descriptions: every program taken up` comes where R2's
  would. This is so when the `Makefile` was added or deleted, when
  either side's make fails, and when the `Makefile` of either side lacks
  a variable or function the description is made from, so a description
  is never made with a part missing, and when making it would write
  anywhere but its own scratch folder.
- **R4:** The file the design makes the build description with is added
  to mutation-scope R4's list: a change to it takes up every program, but
  for a change only to its comment or blank lines, as for R4's step
  scripts.
- **R5:** git's failures follow mutation-scope R7: when reading the
  base's `Makefile` fails other than because the base has none (R3), the
  check fails with git's message before any program is planned, built or
  mutated, and the store is still trimmed.
- **R6:** R1 to R5 apply only where mutation-scope's scope does: not with
  no base (its R6), nor with `MUTATION_PROGRAMS` set (its R8), nor in
  `scripts/mutation`. Nothing is described when the branch has no
  Makefile change.

### Documents

- **R7:** The README's "The audit's mutation check" bullet says that a
  `Makefile` change takes up only the programs whose build commands,
  sources or what they are made from it changes, and names R2's and R3's
  lines; the check's own scripts still take up every program.
  `docs/README.md`'s Specs list gains `mutation-scope-narrow`.
- **R8:** mutation-scope's spec R4 and its Assumption that a `Makefile`
  change reaches every program gain a last line `Now:
  mutation-scope-narrow R1.`, and that spec one change log row naming
  this task.

### The audit's quick checks in the gate

- **R9:** Every `scripts/check` run (the commit run, `--static` and
  `--all`) runs four checks over the whole tree, with the audit's
  commands and settings: `duplication` (jscpd over the checkout, by its
  config), `c complexity` (lizard on `src`, at most CCN 10 and 60 lines a
  function), `python complexity` (the same limits on `tools`) and
  `python dead code` (vulture, by `pyproject.toml`). `--only <name>` runs
  each, as for any check. Each prints, fails and counts in `Failed:` as
  the gate's other checks do.
- **R10:** The audit no longer runs the four as checks of its own: its
  `gate` step runs them in `scripts/check --all`, or is skipped only on a
  full-run pass of the same tree, which ran them. So every audit still
  checks its tree with them, and its output has no `duplication`,
  `c complexity`, `python complexity` or `python dead code` check line.
- **R11:** `scripts/check`'s opening comment names the four, and
  `scripts/audit`'s no longer lists duplication, complexity and dead
  Python code among its own checks; the README's sentence on what
  `scripts/check --all` runs says the gate runs them in every run.

## Interfaces

- The end of the audit's `c mutation tests` result lines, mutation-scope's
  Interfaces with one line more, only when the branch has a Makefile
  change and R6 doesn't exclude it:

  ```text
  the Makefile's change reaches <n> of <t> programs
  left out <l> of <t> programs, unchanged on this branch
  built <b> of <m> programs, the rest unchanged since they were built
  ...
  ```

  or, in R3's case, `could not compare the programs' build descriptions:
  every program taken up` in place of the first line.
- `scripts/check` has four more checks, named as R9 says, in every mode.
  The audit has four fewer (R10). Every option and exit status of both
  is unchanged.

## Quality requirements

Each is measured once, at the finish, on the M4, warm.

- **Q1:** On a branch whose only change is a `Makefile` change that
  touches no program's build, such as a comment, the audit's scope takes
  up 0 programs: its result is R2's line with `<n>` 0 and `left out <t>
  of <t> programs`. Measured by a run of the scope step alone, not a full
  audit (baseline: every program, about 70 minutes of mutation).
- **Q2:** On that branch the scope step takes at most 120 s.
- **Q3:** The four checks of R9 add at most 10 s, together, to a commit
  run of `scripts/check` (baseline: about a second each in the audit).

## Constraints

- No check is removed: the four run in every audit's gate step or its
  full-run pass (R10).
- Bash and make for the scripts and the description, Python for the
  comparison, in the scope tool's pure core. The Python is tested by
  pytest naming `Covers: mutation-scope-narrow R<n>`; no bats test is
  added (mutation-scope R36), so the Bash and make parts are checked by
  hand at the finish.
- Steps stay in the checkout's instance, sandboxed per step (ADR 0007);
  nothing is added to the store. Vendor sources stay unmodified, and the
  vibes plugin isn't changed.

## Assumptions

- Unattended decision: the base's and the branch's descriptions are both
  made over the branch's working tree, the `Makefile` alone swapped, so
  any difference is the `Makefile`'s and every other change keeps its
  own rule. Not chosen: describing the base's whole tree, which needs a
  checkout of the base and shows every branch change again.
- Unattended decision: the description holds the commands make would run
  for a program's generated files, native libraries and reference images,
  so a `Makefile` change to how a library is built takes up the programs
  that link it. Not chosen: compile and link commands only, which would
  miss those; any such change taking up every program.
- Unattended decision: when a description can't be made, every program
  is taken up and a line says so (R3), erring towards including. Not
  chosen: failing the check; taking up none.
- Unattended decision: R2's line shows how many programs the `Makefile`
  change reached, so a long audit says why. Not chosen: no line.
- Unattended decision: the four checks run in every `scripts/check` run
  (R9), since each takes about a second and the commit is where a failure
  costs least. Not chosen: `--all` only, which finds them at the end of a
  batch, not at the commit.
- Unattended decision: the audit drops its own four (R10), since its gate
  step runs them or rests on a full-run pass that did. Not chosen:
  running them in both, twice an audit.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | Scope | Paths moved by source-layout. | source-layout R14. |
