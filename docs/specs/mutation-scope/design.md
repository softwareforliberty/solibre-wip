# Design: mutation-scope

## Kind of software

Scripts and a small tool: `scripts/audit` and the new `scripts/mutation`
in Bash, glue around git, make and the instance's steps, and the rules
that decide which programs a branch changed in a Python tool, since
they are set logic over paths that Bash shouldn't hold (BASH idioms,
"shell is glue"). The architecture README's page alone applies: a pure
core for the rules, thin edges around it.

## Approach

The audit's check keeps its flow and gains one step between the
equivalent-mutant check and the plan: it narrows the program list to the
changed programs. The host asks git for the branch changes, and a step
runs the scope tool over them with what the Makefile says each program
is made from and the gate's header lists; the tool prints the changed
programs. Everything after that is today's code, run on fewer programs.

R4's settings and step scripts move, unchanged, from `scripts/audit`
into a file of their own, `scripts/mutation-steps.sh`, so "a change to
them" is a change to that file. Before comparing, comment and blank
lines are dropped from both sides, so a comment edit takes up nothing.

`scripts/mutation` sources `scripts/audit`, as `scripts/test-one`
sources `scripts/check`, and runs the same check with a selector that
keeps every program, through the same front and run as the audit's
(`audit_run`). No check or run code is copied, and `scripts/mutation`
reaches `scripts/mutation-steps.sh` and `start-priority.sh` only
through `scripts/audit`.

**R17:** the check's steps need, from the audit's earlier work, only the
vendor folders: the listing makes its own `paths.h` in a scratch
`OBJ`; the plan and mutation steps' make builds the reference images,
generated headers and native builds into the build tree, which those
step kinds see writable, from the store and the vendor folders (two-
instances design, Kinds); a fresh checkout's build tree is an overlay
of a seed tree. So `scripts/mutation` runs `make vendor` first, as a
check named `vendor`, which fetches only what the store lacks. It needs
no header lists, as it takes up every program.

Alternatives not chosen:

- The rules in Bash inside `scripts/audit`: joins of paths against
  programs, units and generators, far past what Bash holds well.
- The Makefile's database (`make -p`) for the generators' inputs: it
  would follow every rule without a list, but its output for grouped,
  static-pattern and secondary-expansion rules is a fact to research
  and a format to parse. The goal reads the same variables the rules
  use instead.
- A shared library both scripts source, `scripts/lib/mutation/`: it
  would move most of the check's code for no caller but these two;
  `scripts/test-one` set the pattern of sourcing the main script.
- Comparing each named variable's value at the base and the branch:
  reading the base's `scripts/audit` means sourcing it or parsing Bash.
- Taking up every program when the scope step fails: hides a broken
  scope behind a slow audit. It fails the check, as a failed listing
  does.

## Components

### Mutation steps (`scripts/mutation-steps.sh`)

- **Job:** hold R4's settings and step scripts: `MUTATION_MIN`,
  `MULL_TIMEOUT_MS`, `MULL_CC`, `MULL_CXX`, `EQUIVALENT_MUTANTS`,
  `MULL_KEY`, `MULL_PROGRAM`, `PLAN_BUILDS`, `MULL_SCORE` and
  `PRINT_PROGRAMS`, with their comments, as `readonly` variables, and
  nothing else.
- **Depends on:** nothing.
- **Interface:** the variables, as `scripts/audit` reads them today.
- **Entry points:** the file, sourced by `scripts/audit` only
  (`mutation-steps-entry`).

### C mutation check (`scripts/audit`)

- **Job:** the `c mutation tests` check: list, check the equivalent
  mutants, narrow the programs, plan, mutate, print the result lines,
  trim.
- **Depends on:** Mutation steps, Instance (`instance::step`, with
  `--stdin`), the time lines library, git on the host, Scope tool
  through its command, the Makefile goals.
- **Interface:**
  - `c_mutation_tests <selector>`: runs the check; `<selector>` is the
    name of a function that narrows the caller's `programs` and
    `sources` arrays and sets `scope_lines`, the lines that go just
    before the `built` line. `MUTATION_PROGRAMS` (R8) is applied
    before it and, when set, replaces it.
  - `changed_programs`: the audit's selector (R1 to R7, R11).
  - `every_program`: keeps every program and sets no line (R13).
  - `branch_changes <base>`: prints the branch changes as NUL-separated
    `<A|M|D>` and path pairs, a rename as `D` and `A` (`git diff
    --name-status -z --no-renames <base>`, then the untracked files as
    `A`), with `scripts/mutation-steps.sh` dropped when its lines but
    comments and blank ones equal the base's.
  - `audit_run <checks> <args>...`: the front and the run both commands
    share, moved out of `main`: without the body word, the priority
    launch of the calling script (`$0`) with it; with it,
    `body_folder`, the `cd`, `start_run run --audit`, the function
    `<checks>`, `step::print_slowest` and the `Failed:` exit.
    `main` becomes `audit_run audit_checks "$@"`, `audit_checks`
    holding today's check lines, with `check 'c mutation tests'
    c_mutation_tests changed_programs`.
- **Entry points:** `scripts/audit` (command), and its functions for
  `scripts/mutation` and the bats tests, which source it.

### Scope tool (`tools/mutationscope/`)

- **Job:** decide the changed programs from the branch changes and the
  programs' inputs (R2 to R5).
- **Depends on:** the standard library only.
- **Interface:**
  - core `scope.py`, pure: `changed_programs(changes, programs,
    generated, decoded, bundles, header_lists, every) -> list[str]` in the
    programs' order, `header_lists` being `None` when the gate folder
    has none (R2's fallback), and `every` the paths a change to which
    takes up every program. It holds R2's data exclusions and R4's
    paths as constants, but for the equivalent-mutant list's, which the
    check passes from `EQUIVALENT_MUTANTS`, so the path has one home.
  - edge `cli.py`: `python -m tools.mutationscope --inputs <file>
    --obj <prefix> --header-lists <folder> --root <checkout>
    --every <path>`, the
    changes on stdin; parses the goal's lines and the units' `.d` files,
    lists the bundles (`src/*/*/`), normalises every path to the
    checkout's relative form, the goal's `<prefix>` becoming
    `build/obj`; prints one changed program a line; exits 2 on a usage
    or input error, with its message on stderr.
- **Entry points:** `python -m tools.mutationscope` and the package
  `tools.mutationscope`, whose `__init__.py` exports
  `changed_programs` and the boundary types for the tests.

### Mutation inputs goal (Makefile)

- **Job:** print what each program is made from, for the scope tool:
  `_print-mutation-inputs` prints, one fact a line, `program <p> <test
  source>`, `source <p> <path>` for each of `test_sources` and of its
  subject's sources, `include <p> <folder>` for each `-I` folder,
  `generated <file> <input>` for each generated header or source a
  program compiles or may include, and `decoded <folder> <input>` for
  each input of the reference images `_references` makes.
- **Depends on:** the variables the rules use. Each generator's inputs
  move into one variable its rule and the goal both read, such as
  `PATHS_INPUTS := config/paths.kdl $(PATHGEN_SRC)`, so they can't drift.
- **Interface:** the goal, run with a scratch `OBJ` as the listing is.
- **Entry points:** `make -s _print-mutation-inputs`.

### Whole-tree command (`scripts/mutation`)

- **Job:** R13 to R18: the usage check, then `audit_run
  mutation_checks "$@"`, `mutation_checks` being `check 'vendor' make
  vendor` and `check 'c mutation tests' c_mutation_tests
  every_program`.
- **Depends on:** `scripts/audit`, sourced.
- **Interface:** the command; no argument.
- **Entry points:** `scripts/mutation`.

### Removed: Python mutation testing (R24)

What goes, and nothing else:

- `scripts/audit`: the `python mutation tests` check line, the
  `mutation_tests` function, `MUTATION_SCORE`, and the opening comment's
  "the changed Python modules". `BASE_BRANCH` stays (the scope uses it),
  and so do `MUTATION_MIN` and the `mutants/` folder, which the C check
  uses.
- `pyproject.toml`: `[tool.mutmut]`. The `subprocess` marker stays,
  since tests carry it; its description loses mutmut.
- Tests of what goes: `audit.bats`' mutmut cases and stub line. The
  Python unit tests stay.
- Docs: R25's `Now:` lines and change log rows.

### Removed: the shell coverage check (R26)

What goes, and nothing else:

- `scripts/audit`: the `shell coverage` check line, `shell_coverage`,
  `coverage_jobs`, `coverage_file_jobs`, `COVERAGE_DIR`,
  `COVERAGE_PARTS`, `COVERAGE_JOBS`, `COVERAGE_SLOW`, `BATS_PATHSPEC`
  (only the coverage run reads it in the audit), `start_run`'s
  `cleanup_path` of `build/coverage/shell-parts`, and "shell script
  coverage" in the opening comment. `INSTANCE_CLI` stays
  (`text_area_speed` uses it).
- `scripts/coverage_summary.py` and `tests/scripts/coverage_summary.bats`.
- `audit.bats`' shell coverage cases; `check_lines.bats`' test that the
  audit's bats list leaves out the host and sandbox tests checks
  `scripts/check` alone.

What stays: everything the later task removes. (`scripts/check`'s bats
lists and the bats tests go later, by R36.)

### Moved to a later task (follow-ups 9 and 3)

Not touched here: the `Dockerfile`, `docker/`, the `coverage` and
`mutmut` step kinds, the `coverage/` folder, `bats` in the image and the
step sandbox's bats tests, and `.editorconfig`'s `[coverage/**]`
section. Found while designing it, for that task: kcov's stage
is separate and its `COPY --from=kcov` is among the final lines, so
removing both rebuilds only late layers; the `libcurl4t64`/`libdw1t64`
`RUN` is early, and removing it would rerun Mull's pinned `apt-get`; by
`requirements.txt`'s `# via` lines, mutmut alone needs `click`, `libcst`,
`pyyaml`, `setproctitle`, `textual` and `mdit-py-plugins`.

### Removed: the bats tests (R36 to R40)

What goes, and nothing else:

- Files: every `*.bats` outside `docker/`, and `tests/scripts/`,
  `tests/build/` and `tests/host/` whole (their only other files are
  the bats helpers `shard.bash`, `instance_support.bash` and
  `disabled_applets.bash`).
- `scripts/check`: the `shell tests` and `sandbox` checks;
  `BATS_PATHSPEC`, `HEAVY_BATS`, `STATIC_BATS`, `BATS_JOBS`,
  `BATS_SHARDS` and its `--tmp` options; `select_bats`, `bats_jobs`,
  `bats_file_jobs`, `bats_in_parallel`, `sandbox_tests`,
  `runs_sandbox_tests` and the `INSTANCE_CLI` comment about bats jobs
  (the variable stays where other code uses it); the `host-tests` rule;
  the rules' `':!tests/scripts/check_lines.bats'` and
  `':!tests/scripts/audit.bats'` exclusions; the opening comment's bats
  sentences; `--static` keeps its meaning (every check, no unit test).
- `scripts/audit`: `build_outputs` and `amd64_tools` and their check
  lines; `amd64 image` stays (spec Assumptions).
- `scripts/test-one`: the `*.bats::*` and `*.bats` cases, `run_bats` and
  `bats_filter`; a `.bats` argument falls to the usage line.
- `# Test:` lines naming a bats file in `scripts/` (not `docker/`);
  `.editorconfig`'s `[*.bats]`; the `Makefile`'s `! -name '*.bats'` and
  its toolchain comment naming the bats file; GLOSSARY's Heavy bats file.
- Line rules (R38): `full-run-pass-source` becomes a `check-lines.sh`
  rule over `scripts/*` and `tests/*` (a `source` or `.` line naming
  `full-run-pass.sh` in a file other than `scripts/check` and
  `scripts/audit`), and `native-prefix-in-checkout` one over the
  `Makefile` (a `*_NATIVE_PREFIX :=` or `=` line whose value doesn't start
  with `$(CURDIR)/`, as the audit's bats test checked it), each run as a
  `scripts/check` host check and named by a `Check:` line in its breach;
  the
  `helper-imports-streams` and `host-tests` breaches go. rules-bite runs
  `scripts/check --only <check>` for every breach left, which needs no
  bats file.
- Docs (R40): the README sections the spec names, and `Now:` lines on
  each earlier requirement that names a bats file or one of the four
  checks, found by grep over `docs/specs/*/spec.md`.

What stays: the step sandbox's own bats tests under `docker/`, `bats`
in the image and `scripts/instance sandbox-tests`, for the later image
task; `scripts/smoke-test.sh` and the audit's `smoke test`; the Python
tests and the C and C++ unit tests.

## Boundary types

- **Change:** a status (`added`, `modified`, `deleted`) and a checkout-
  relative path; made by the cli from the NUL pairs on stdin.
- **ProgramInputs:** a program's name, test source, sources (the source
  list and subject's sources) and include folders; made by the cli from
  the goal's lines.
- **Generated, decoded:** maps from a generated file, or a decoded
  folder, to its input paths; from the goal's lines.
- **Header lists:** a map from a unit (`<kind>.objs/<source stem>`) to
  the headers its `.d` file names, or `None`; the core joins units to
  programs by kind and source stem.

Paths become checkout-relative in the cli, nowhere else.

## Flows

- **The audit's check (R1 to R12):** the listing and the
  equivalent-mutant check, over every program (R9), as today. Then,
  unless `MUTATION_PROGRAMS` is set (R8), `changed_programs`:
  `git merge-base HEAD master`; with no `master` or no common commit,
  every program is kept and `scope_lines` gets R6's line (R6); any
  other git failure prints git's message and fails the check (R7).
  Otherwise `branch_changes` goes on stdin to one `obj` step, the kind
  `scripts/test-one` reads the same header lists with, which runs the
  goal into its `/tmp` with a scratch `OBJ` and the scope tool over it
  and the gate folder (`scripts/gate-folder.sh`). The programs it
  prints, in the listing's order, are kept; `scope_lines` gets R11's
  line. With none kept, the check prints the equivalent lines,
  `scope_lines` and R12's zero lines, and plans nothing (R12);
  otherwise it plans, mutates and prints as today (R10). The trim runs
  last, whatever happened (R9).
- **`scripts/mutation` (R13 to R18):** any argument: usage, exit 2,
  before the priority launch (R14). The body opens the run as the audit
  does, which takes and empties its folders or waits for them (R16,
  R18), runs the two checks (R17, R13) and prints as the audit (R15).

## State and concurrency

- The branch changes are a host file in the run's `CLEANUP_DIR`; the
  goal's output lives in the scope step's `/tmp`. Neither outlives the
  run.
- `scope_lines` and the program arrays are the check's locals, set by
  the selector it calls.
- Two runs in one instance: Instance's holds, as `run --audit` takes
  them today (R18); nothing new.

## Errors

- The scope tool exits 2 with a message on a bad input; the check
  prints the step's output and fails, as for a failed listing. git's
  failures other than R6's fail the check with git's message (R7).
- Every failure inside the check still reaches the trim (R9), and the
  check's output shows only when it fails, as today.
- `scripts/mutation`: usage to stderr and exit 2 (R14); a failed
  `vendor` or `c mutation tests` check prints `Failed: <names>` and
  exits 1 (R15, R17).

## Dependencies

None new: git, GNU make and the Python standard library are the
project's already.

## Testing

- **Scope core:** pytest in `tools/mutationscope/tests/`, which joins the
  Makefile's Python test folders (`_test`) and `pyproject.toml`'s, as
  `tools/inputtrace/tests/` did; plain values, one
  test per rule of R2 to R5 and each acceptance in the spec (the
  `paths.h` and `tools/imagecmp/` ones with the goal's lines for those
  generators). The cli: parsing of the NUL pairs, `.d` files with
  continuation lines, absolute and relative paths, a missing folder.
- **The goal:** a bats test runs it in a step and checks the lines for
  a known program, `paths.h`'s inputs and the reference images, and
  that every generated file a header list in the gate folder names has
  a `generated` line, so a new generator can't be missed.
- **The check:** `tests/scripts/audit.bats`, with its existing seams
  for steps: selection, R6, R7, R8, R12's lines and the order of every
  line (R11). `tests/scripts/mutation.bats`: R13 to R16 and R18's holds
  through the instance's seams.
- **R17's acceptance** needs a new worktree's instance: run once at the
  finish.
- **Q1, Q2:** audits at the finish, read from the `took:` summary.
- **After R36:** the bats tests above, built in batches 1 to 4, are
  deleted with every other bats file; the Bash requirements they covered
  are checked by the finish's runs (spec Assumptions). R36 to R39 are
  checked by their acceptance commands (`git ls-files`, `git grep`,
  `rules-bite`) and a full run and an audit at the finish.

## Traceability

| Id | Components |
| --- | --- |
| R1 | C mutation check, Scope tool |
| R2 | Scope tool, Mutation inputs goal |
| R3 | Scope tool, Mutation inputs goal |
| R4 | Scope tool, Mutation steps, C mutation check (`branch_changes`) |
| R5 | Scope tool |
| R6 | C mutation check |
| R7 | C mutation check |
| R8 | C mutation check |
| R9 | C mutation check |
| R10 | C mutation check |
| R11 | C mutation check |
| R12 | C mutation check |
| R13 | Whole-tree command, C mutation check (`every_program`) |
| R14 | Whole-tree command |
| R15 | Whole-tree command |
| R16 | Whole-tree command |
| R17 | Whole-tree command |
| R18 | Whole-tree command |
| R19 | README |
| R20 | C mutation check, Whole-tree command (opening comments) |
| R21 | README |
| R22 | `docs/README.md` |
| R23 | Earlier specs' `Now:` lines and change logs |
| R24 | Removed: Python mutation testing |
| R25 | Earlier specs' and designs' `Now:` lines and change logs |
| R26 | Removed: the shell coverage check |
| R27 | Earlier specs' `Now:` lines and change logs |
| R28 to R35 | Removed |
| R36 | Removed: the bats tests |
| R37 | (a record in the spec) |
| R38 | Removed: the bats tests (line rules) |
| R39 | Removed: the bats tests |
| R40 | README, earlier specs |
| Q1 | C mutation check, Scope tool |
| Q2 | C mutation check, Scope tool |
| Q3 | Removed |

## Boundary rules

Each is a `scripts/check-lines.sh` rule run by `scripts/check`'s
`boundary_rules`, with a breach in `scripts/breaches/`:

- `scope-core-pure`: `tools/mutationscope/scope.py` imports only
  `__future__`, `collections.abc`, `dataclasses`, `enum` and `typing`.
- `scope-entry`: outside `tools/mutationscope/`, code and tests name
  only the package (`python -m tools.mutationscope`, `from
  tools.mutationscope import ...`), never one of its modules.
- `mutation-steps-home`: no file but `scripts/mutation-steps.sh`
  assigns any of its ten variables (`readonly <NAME>=` or `<NAME>=` at
  a line's start), so R4 sees every change to them.
- `mutation-steps-entry`: no file but `scripts/audit` sources
  `scripts/mutation-steps.sh` (a `source` or `.` line naming it), so the
  recorder's text has one way in and `inputs-entry` keeps its intent.
- `inputs-entry` (gate-speed-3, amended): the recorder's text lives in
  `scripts/mutation-steps.sh`, which replaces `scripts/audit` among the
  files the rule leaves out; `scripts/audit` is checked again.
- gate-speed-3's rule that only `scripts/audit` uses `start-priority.sh`
  holds: `scripts/mutation` reaches it through `audit_run`.
- gate-speed-3's and mutation-build-reuse's designs get a `Now:` line on
  their `inputs-entry` rule (the recorder's text is in
  `scripts/mutation-steps.sh`, sourced only by `scripts/audit`, and
  `scripts/mutation` reaches it through `scripts/audit`), gate-speed-3's
  also on its `start-priority.sh` rule, each with a change log row
  (spec R23).
- R38: `full-run-pass-source` and `native-prefix-in-checkout` become
  `check-lines.sh` rules run as `scripts/check` host checks, their
  breaches naming them by `Check:`; `host-tests` and the
  `helper-imports-streams` breach go (design, Removed: the bats tests).

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-12 | Removed: Python mutation testing, Traceability | Lists what R24 removes: the check and its code, mutmut's config and their tests; the package and step kind stay unused | The user's explicit decision (spec R24) |
| 2026-12-12 | Boundary rules | `scope-entry` leaves out the tool's own tests (`tools/mutationscope/tests/`) as well as the tool, as `fuzz-entry` does for its tests, so they may import its modules | Batch 1: the cli tests call `tools.mutationscope.cli` directly, since subprocess tests escape mutmut |
| 2026-12-12 | Removed: the shell coverage check, Traceability | Lists what R26 removes and what stays | The user's explicit decision (spec R26) |
| 2026-12-12 | Removed: Python mutation testing, Removed: the shell coverage check, The image change | kcov, the `coverage` step kind and folder, and the editorconfig section go; mutmut's package (by its `# via` closure, offline) and step kind go in the same late image change; the kcov libraries' layer stays to keep the apt layers cached | The user's decision to remove kcov now, accepting one image rebuild |
| 2026-12-12 | Removed sections, Moved to a later task | The image change, step kinds, `coverage/` folder, kcov test and comments leave this task; what was found about them is kept for the later task | The user's decision to move the dev image change out (spec Scope) |
| 2026-12-12 | Bats scope, Testing, Traceability, Boundary rules | New `scripts/change-scope.sh` holds the base, the branch changes (moved from the audit), R28's infrastructure rule and R29's table; `scripts/check`'s `select_bats` and `sandbox` check use it | Spec R28 to R35 (follow-up 10 folded in) |
| 2026-12-13 | Removed: the bats tests, Testing, Traceability, Boundary rules | Bats scope and `change-scope.sh` are dropped; every bats file outside `docker/` and what runs them go; two line rules become gate checks | The user's decision to remove every bats test (spec R36 to R40) |
| 2026-12-13 | Scope tool (`tools/mutationscope/`), Testing, Change log | Paths moved by source-layout. | source-layout R14. |
