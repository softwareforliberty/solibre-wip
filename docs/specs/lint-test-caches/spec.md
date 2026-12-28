# Spec: lint-test-caches

## Summary

On a branch that changes no C++ and no test program, `scripts/check --all`
still took 5,075 s (2026-12-13, branch `vibe/mutation-scope`): `c++ lint`
3,353 s, because a full run analyses every source again, and `tests`
1,299 s, because a full run runs every program again. A commit that
changes the gate's own files took 955 s in the gate (`c++ lint` 410 s,
`shell lint` 268 s), and its rules-bite about 30 minutes more in one
clang-tidy step (follow-up 3, `.vibes/ideas/rules-bite-clang-tidy.md`).

This task makes every run take clang-tidy's clean results and the test
programs' pass records by what each source or program really reads, by
content, so a `Makefile` or flag change that leaves a source's compile
and headers, or a program's build and data, as they were re-lints and
reruns nothing; has a commit run lint only the changed shell files and
those that source them; and
rebuilds the dev image without kcov, mutmut and bats, which the user
removed (mutation-scope, Assumptions), in the same task so the image's
one full miss coincides with the new keys' one. Whoever runs the gate uses
the result: vibes' commit gate, its check-all and audit, and developers.

## Scope

**In scope:**

- `scripts/check` (`c++ lint`, `shell lint`, `tests`), `scripts/tidy-cached.sh`,
  `scripts/tidy-one`, `scripts/tidy-cache-owners.sh`, the Makefile's test
  rules and test data list, `tools/store` where pass records or clean
  results need it, and their Python tests.
- The dev image: `Dockerfile`, `docker/requirements.txt`, `docker/step-sandbox/`,
  Instance's step kinds and fixed folders (`scripts/lib/instance/`,
  `scripts/instance`), `.editorconfig`.
- `scripts/audit`'s `disk manifest` check, which prints more when it
  fails (R25).
- The README, `docs/README.md`, `GLOSSARY.md`, and the `Now:` lines and
  change log rows R24 gives earlier specs.

**Out of scope:**

- cppcheck's cache, the secrets scan and every other check's file
  selection; `shell format`, which checks every shell file in every run.
- The audit's `c++ edges` lint (the Makefile's `GUICHECK_TIDY` and
  `DISPLAY_TIDY`), Mull's pass records and the mutation scope.
- Which test data a program reads: it stays one set for every program
  (Assumptions). The Python tests, which run in every run as today.
- The vibes plugin, rules-bite included.

## Definitions

- **Commit run, static run, full run, changed file:** as gate-speed's
  Definitions. In a gate copy the changed files are what's staged.
- **Clean result:** what clang-tidy's cache remembers of a C++ source that
  clang-tidy found clean (exit status 0, nothing on stdout), under its
  lint inputs.
- **Lint inputs** of a C++ source: the arguments clang-tidy compiles it
  with and the content of any `--config=` file among them; the content of
  every file its preprocessing read, system headers included; every path
  where its preprocessing looked for a file and found none; its path;
  clang-tidy's version; and everything `--dump-config` prints for it, as
  today (gate-speed R2; gate-speed-2 R12 to R14 stay deferred). A
  change to the image may count as a change to every source's lint inputs.
- **Pass record:** the store's record that a test program passed
  (shared-store R26), with the coverage file a coverage build keeps in it.
- **Run inputs** of a test program: its build (the content of each of its
  objects' inputs as mutation-build-reuse's build inputs define them, its
  link command, and the content of every library it links); the content
  of every shared library it loads when it runs; the test data (R12); and
  the image's id.
- **Gate-file commit:** a commit that changes `scripts/check` or the
  `Makefile`, so vibes' rules-bite proves every breach again.
- **Shell file:** a file `scripts/check`'s `gate_shell_files` lists: one
  shfmt finds by extension or `#!` line, and the Bash bundle's `profile`.

## Requirements

### clang-tidy takes a clean result by its real inputs

- **R1:** Every run of `c++ lint` takes a clean result: a commit, static
  or full run, in a checkout, a gate copy, a child worktree or a
  rules-bite worktree, and `scripts/tidy-one`. A source whose lint inputs
  are those of a clean result isn't analysed. This replaces "a full run
  analyses every source" (gate-speed R2, gate-speed-2 R15, gate-speed-3
  R16). Acceptance: two full runs in a row on the same tree, the second
  in another checkout, the second analyses no source.
- **R2:** Lint inputs are compared by content, never by a file's time or
  size, or by the folder the checkout or copy is in. Acceptance: after a
  passing full run, touching every tracked file, or making a gate copy of
  the same tree, re-lints nothing.
- **R3:** A source is analysed when any of its lint inputs differs from
  every clean result's, and only then. Acceptance, after a passing full
  run, each alone: a header changed re-lints exactly the sources whose
  preprocessing read it; a header added where a source's preprocessing
  looked for one and found none, such as earlier on its include path,
  re-lints that source; a flag `make _print-cxx-flags` prints changed
  re-lints every source; a `Makefile` change that changes neither the
  printed flags nor any generated header's content re-lints nothing.
- **R4:** As before (gate-speed R2): only a clean run is remembered, and
  a source with a finding is analysed in every run.
- **R5:** Each run analyses as many sources at once as its step has
  processors, in a gate copy and a rules-bite worktree too.
- **R6:** A clean result that is missing, partly written or unreadable is
  a miss: the source is analysed, and the run neither fails for it nor
  takes the source as clean. Two runs writing results at once, in any
  checkouts, never leave a partly written one another run takes.
- **R7:** Clean results stay in the store's `tidy-cache/` folder, which
  isn't an entry (ADR 0006), under keys of their lint inputs that replace
  today's (gate-speed-3 R17). A full lint's owner list holds every key it
  found or took as clean, and a gone owner's keys are removed only as
  shared-tidy-cache R4 to R6 say; the store's trim never removes one.

### Test programs rerun by their real build

- **R8:** Every run that runs the unit tests, a full run included, runs a
  C or C++ test program, in the gate's build and in its coverage build,
  only when no pass record holds its run inputs. This replaces "a full run
  runs every program" (gate-speed R4).
- **R9:** A coverage report that passed before with the same pass records,
  `gcovr.cfg` and gcovr version is printed again, not made again, in a
  full run too (gate-speed R4).
- **R10:** A program runs when any of its run inputs differs from every
  pass record's, and only then. Acceptance, after a passing full run, each
  alone: a `Makefile` change to a comment, or to a recipe no test program
  is built from, such as the kernel's, runs no program; a changed compile
  flag of one program kind runs that kind's programs only; a changed
  source or header runs the programs built from it; a native library
  rebuilt with other bytes runs the programs that link or load it; a
  changed test data file runs every program.
- **R11:** Run inputs are compared by content, never by file times, and
  no build stamp or recipe text counts but through what it builds.
- **R12:** The test data is the set of files gate-speed R4's test data
  sum covers today (`LIST_TEST_DATA`), less the build stamps
  (`$(OBJ)/stamps/*`).
- **R13:** As before, a program that fails gets no pass record, and a
  missing or unreadable record only runs the program again.

### Shell lint on the changed files and their sourcers

- **R14:** Outside a full run, `shell lint` checks the changed shell files
  and every remaining shell file that sources, directly or through any
  number of files, a changed shell file or a path the commit deletes or
  renames away; not the files a changed file sources (replacing
  gate-speed R6 outside a full run). A file **sources** the path named by
  each of its `# shellcheck source=` directives other than `/dev/null`,
  and, on a `source` or `.` line with no such directive, its path when
  that is a constant string; a directive's or line's path is taken from
  the top of the checkout, or failing that from the file's own folder. A
  path built at run time, such as from `BASH_SOURCE` or a variable, under
  no directive or under `source=/dev/null`, sources nothing. With no file
  to check, it runs no ShellCheck and passes. A full run checks every
  shell file, as before.
- **R15:** In every run, ShellCheck runs with external sources on (`-x`),
  so each file it is given is checked with the files it sources read, and
  its result is the full run's result for that file, whatever else it is
  given; it reports no finding located in a file it wasn't given (source:
  research/shellcheck-partial.md). Acceptance: a commit changing only
  `scripts/tidy-one`, which nothing sources, gives ShellCheck that file
  alone, and passes when a full run passes; one changing only
  `scripts/step-times.sh` gives it that file, `scripts/check`,
  `scripts/audit`, `scripts/lib/instance/instance.bash`, every file that
  sources one of those, such as `scripts/instance` and `scripts/mutation`,
  and not `scripts/tidy-one`, whose directive is `source=/dev/null`; one
  deleting `scripts/run-times.sh` gives it `scripts/build-image.sh`,
  `scripts/prune-checkouts.sh` and the files that source them, and fails
  as the full run would.

### The dev image without kcov, mutmut and bats

- **R16:** The image has no kcov: the `kcov` stage, its `COPY --from=kcov`,
  and the `RUN` installing `libcurl4t64` and `libdw1t64` for it, with its
  comment, go. Only kcov loads `libdw.so.1`; `libcurl4t64` stays
  installed as apt's dependency of `curl`, `cmake` and `llvm-18`
  (source: research/kcov-libs.md).
- **R17:** The image has no bats: the `bats` package; the step sandbox's
  tests (`docker/step-sandbox/tests/`, `docker/step-sandbox/sandbox-tests`)
  and the `COPY` lines that install them; and `scripts/instance
  sandbox-tests` with Instance's code for it. `scripts/instance
  sandbox-tests` then prints the usage, without `sandbox-tests`, and exits
  as for any unknown verb. Acceptance: `git ls-files '*.bats'` lists
  nothing.
- **R18:** `docker/requirements.txt` loses `mutmut` and each package
  whose `# via` lines name only removed packages: `click`, `libcst`,
  `pyyaml`, `setproctitle`, `textual` and `mdit-py-plugins`. Its header
  comment no longer names mutmut. Every other line stays as it is: the
  file is edited by hand, offline, not regenerated. Acceptance: in the
  built image, `/opt/solibre-python/bin/pip check` exits 0 and
  `pip show mutmut` fails.
- **R19:** The `mutmut` and `coverage` step kinds go, from Instance and
  the step sandbox's list of kinds; asking for either gets the unknown
  kind error as any other unknown kind does. No run holds, empties or
  makes the work volume's `coverage/` folder, and `.editorconfig` loses
  its `[coverage/**]` section.
- **R20:** Every other package, pin, stage and tool stays, but for any
  apt pin the archive no longer serves, which is set to the version
  `scripts/apt-pin-versions` prints as current, so the image builds.

### Documents

- **R21:** The README's gate section says every run, a full run included,
  takes clang-tidy's clean results and the test programs' pass records by
  content, so a change that leaves a source's or program's inputs as they
  were re-lints and reruns nothing; that a commit run's `shell lint`
  checks the changed shell files and those that source them, and a full
  run every one; and it
  drops kcov, mutmut, bats, `scripts/instance sandbox-tests` and the
  `coverage/` folder wherever it names them.
- **R22:** `scripts/check`'s opening comment and `scripts/tidy-one`'s say
  what R1, R8 and R14 say, replacing the sentences on a full run and a
  child worktree's full run.
- **R23:** `docs/README.md`'s Specs list gains `lint-test-caches`.
- **R24:** These gain a last line `Now: lint-test-caches R<n>.`, joined to
  any `Now:` line they have, and each spec one change log row naming this
  task: gate-speed R2 (R1), R4 (R8, R9) and R6 (R14); gate-speed-2 R12
  (R2, R3), R15 (R1) and R17 (R3, R7); gate-speed-3 R6 (R14), R16 (R1)
  and R17 (R7); shared-store R26 (R8, R10, R12);
  mutation-scope R18 (R19), R24
  (R18, R19), R26 (R16, R19) and R36 (R17); two-instances R25 (R17), R26
  (R19), R28 (R19) and R29 (R16, R19); test-scaffolding R21, R22 and Q4
  (R16).
- **R25:** When `scripts/audit`'s `disk manifest` check finds the disk
  image not replaced after an input changed, its failure also prints the
  exit status and the whole output of the `make build` that should have
  replaced it, which the check discarded. Its pass and fail rules don't
  change. Acceptance: by hand, a check whose `make build` fails shows
  that output.
- **R26:** A C++ test program's link names the native libc++ by `-L` and
  `-l`, so the program's key holds its content (R10): the compiler's
  config file alone gives the library and its folder to the link, where
  no key reads them. Acceptance: `tools/store/tests/test_native_runtime_key.py`.
- **R27:** A run builds a test program only when it is to run (R8, R10):
  a program that has a pass record for its run inputs is not built again
  when a trim took its objects or its link from the store. Its key is
  still worked out, as a real build would, by preprocessing each unit
  whose object is missing (a lazy compile, `store compile --lazy`) and
  linking nothing (`store link --lazy`). A lazy key file's make fragment
  names its entry only in a make without `STORE_LAZY`, so any other build,
  the second pass and `scripts/test-one` included, builds the entry, and
  `store forget` leaves lazy key files. A warm run builds and preprocesses
  nothing more than before. Acceptance: `tools/store/tests/test_lazy.py`;
  by hand, a gate after a trim took a passed program's entries prints no
  compile of it.
- **R28:** A commit's `c++ lint` that finds nothing records, in
  `build/lint-passed` of the checkout, the image's packages, the tree it
  linted and each source's flags. The next commit's lint, and `--only c++
  lint`, analyse or look up only the sources whose result can differ from
  that tree's: a changed or new source; every source that includes a
  changed or removed header, by its last compile's `.d` file or by the
  header's name, through the headers that include it by name; and every
  source whose flags changed. Every source is looked up when there is no
  record, the record's tree is gone, the packages or the flags every
  source takes changed, or any of the lint's inputs that is not a C or
  C++ file under `src/` or `tests/` changed. The record is from the tree
  the lint saw, not from HEAD, so a rebase that brings together a header
  and a source that were never linted together lints them. `--all`,
  `--static` and the audit look up every source, and only a lint that
  looked up every source replaces its owner's list (shared-tidy-cache R2);
  a narrower one adds its keys to the list. Acceptance: by hand, a commit
  changing one source lints that source alone; one changing a header
  lints its includers; one changing `.clang-tidy` lints every source.

## Interfaces

- `scripts/check`, `scripts/tidy-one` and `scripts/test-one`: no option,
  environment variable, exit status or result line changes.
- `scripts/instance`: no `sandbox-tests` verb, in its usage line and its
  opening comment (R17).
- Instance's step kinds: no `mutmut` or `coverage` (R19).

## Quality requirements

Each is measured once, at the finish, on the M4, after a passing full run
of the task's tip in the same checkout, with the image the task builds.

- **Q1:** `scripts/check --all` on a branch whose only change is a
  comment line in `scripts/prune-checkouts.sh` takes at most 1,200 s, with
  `c++ lint` at most 180 s and `tests` at most 300 s (baseline 5,075 s,
  3,353 s and 1,299 s).
- **Q2:** The commit gate's `scripts/check` on a gate-file commit that
  changes a comment line in each of `scripts/check` and the `Makefile`
  takes at most 300 s, with `c++ lint` at most 60 s and `shell lint` at
  most 60 s (baseline 955 s, 410 s and 268 s).
- **Q3:** On that commit, no `c++ lint` run in rules-bite's worktrees takes
  more than 60 s (baseline about 1,800 s, gate-speed-3's Q4 measurement).

## Constraints

- No check is removed or loosened but what the user removed (kcov's,
  mutmut's and bats' checks, mutation-scope R24, R26, R36): a clean result
  or pass record is never taken for a source or program whose inputs
  differ from the ones it was made with.
- The store keeps its rules (ADR 0006, ADR 0012): entries are written
  once and never changed, and this task removes or changes no existing
  kind of entry's layout but the pass records' key. Clean results' keys
  and records in `tidy-cache/` change (R7); it stays a folder of the
  store that isn't an entry, collected by owner lists. Steps stay in the
  checkout's instance, sandboxed per step (ADR 0007).
- POSIX sh for `tidy-cached.sh` and `tidy-cache-owners.sh`, Bash for the
  other scripts, Python 3 in `tools/`, each to its guide; Python tests
  name `Covers: lint-test-caches R<n>`; no bats test is added.
- Vendor sources stay unmodified, nothing under `src/` changes, and the
  vibes plugin isn't changed.

## Assumptions

- The user's decisions (2026-12-12 and 2026-12-13, mutation-scope
  Assumptions): kcov, mutmut and bats go and the image is rebuilt once,
  in this task (follow-up 11, agreed 2026-12-13).
- The user's decision (2026-12-13): a full run takes the content-keyed
  clean results and pass records like any other run (R1, R8), replacing
  gate-speed R2 and R4, gate-speed-2 R15 and gate-speed-3 R16, for
  follow-up 11's aim of `check --all` on an infrastructure change in 15
  to 20 minutes instead of about 85. Not chosen: full runs analysing and
  running everything, as today.
- The user's decision (2026-12-13): no bats tests, so R1, R4, R5, R7 to
  R11 and R13 to R15's Bash parts have no automated test. Their
  evidence is by hand, in the finish report: two full runs and a touched
  tree (R1, R8, R9); a source with a finding, a clean source and a
  store that fails (R4); the commit run's `xargs -P` count (R5); an
  owner-list `collect` run (R7); R10's edits to a Makefile line, a
  fixture, a library and a vendor pin; R14's and R15's three commits
  (`scripts/check`'s `sourced_paths` over a sourced file, a sourcing
  file and a file nothing sources); and Q1 to Q3's measurements. The
  logic in Python (`inputs_key`, the `inputs` command, a program's key)
  has pytest tests in `tools/store/tests/`.
- Unattended decision: no option forces a full run to analyse or run
  everything. Not chosen: such an option.
- Unattended decision: the test data stays one set for every program,
  less the build stamps (R12), so a changed fixture still runs every
  program. Not chosen: each program's own data, by mutation-scope R2's
  folder rules or by tracing its run.
- The coordinator's decision (2026-12-13): a commit run's `shell lint`
  checks the changed files and every file sourcing one of them (R14), as
  a changed file can give a file that sources it a finding (source:
  research/shellcheck-partial.md). Not chosen: the changed files only;
  the joined files both ways, as today.
- The coordinator's decision (2026-12-13): the `RUN` of kcov's libraries
  goes too (R16): removing `bats` from the first `apt-get` already
  rebuilds every later layer, so it costs nothing more. Not chosen:
  keeping it.
- Unattended decision: a `coverage/` folder an existing work volume holds
  is left, empty, and goes with the volume. Not chosen: having a run
  remove it.
- The first run after this task analyses every C++ source and runs every
  program once, as the image's id changes; Q1 to Q3 are measured after
  it.
- Follow-up 3's cause isn't known: `.vibes/ideas/rules-bite-clang-tidy.md`
  suspects full-run reads turned off or one source at a time. R1 and R5
  state the outcome; the design finds the cause.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | Scope, R25 | The audit's `disk manifest` check prints the output of its second `make build`, which it had discarded, when the disk image is not replaced. | The mutation-scope audit failed it once with no trace, and it could not be reproduced: the output is what the next failure needs. |
| 2026-12-13 | R26, Assumptions | A C++ test program's link names the native libc++, and the Bash requirements are checked by hand. | The stamps leaving the test data (R12) left libc++ in no program's key, which R10 needs; there are no bats tests. |
| 2026-12-13 | R26, Assumptions | Paths moved by source-layout. | source-layout R14. |
| 2026-12-17 | R27 | Test programs are built in two passes, lazily first, and only the ones that run are built for real. | W36: at the store's cap, gates spent up to 40 min rebuilding programs that then ran none (`tests 0 run, N passed before`). |
| 2026-12-28 | R28 | A commit's lint looks up only the sources a change since its last clean lint's tree can reach. | Every commit looked up all 907 sources, 854 of them clean before: 72 s of keys beside the test build (process audit, 2026-12-28). |
