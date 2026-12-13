# Spec: gate-speed

## Summary

The commit gate, `scripts/check`, took about 48 minutes on a warm
checkout (measured 2026-11-24), because every commit re-ran every check
on every file: clang-tidy on every C++ source (32 minutes), every bats
file (35 minutes, beside the rest), every unit test program (12
minutes), a secrets scan of the whole tree and ShellCheck on every
script. Commits outlasted the agents' 10-minute command limit again and
again. This task keeps every check, but has a commit's run take only
what its change could affect, and keeps the full run as
`scripts/check --all`. Developers and agents committing in the
repository use the result; the vibes workflow runs `--all` at the end of
each batch.

## Scope

**In scope:**

- `scripts/check`, new `scripts/tidy-cached.sh` and `scripts/test-one`, the Makefile's
  `clean` and its unit test targets, `scripts/prune-checkouts.sh`, their
  tests under `tests/scripts/`, and the README.
- The names of the containers the Makefile, the gate, the audit,
  `scripts/test-one`, `scripts/seed-vendor.sh` and
  `scripts/smoke-display.sh` start (R15).

**Out of scope:**

- `scripts/audit`, which runs every check in full, as before, but for
  R12 and R13.
- What any check checks: every check keeps its tools, flags, rules and
  floors.
- The vibes plugin's own gate hooks.

## Definitions

- **Gate:** `scripts/check`.
- **Commit run:** `scripts/check` with no argument, as the commit gate
  runs it. **Full run:** `scripts/check --all`. **Static run:**
  `scripts/check --static`.
- **Changed file:** a file that differs from `HEAD`: staged, unstaged,
  or untracked and not ignored.
- **Gate container:** the container `myfoss-os-gate$S`, where `$S` is the
  checkout's suffix (parallel-checkouts R1).

## Requirements

- **R1:** `scripts/check` takes no argument, `--all` or `--static`, and
  fails with its usage and status 2 on anything else. A static run runs
  every check but the bats files and the unit tests. A full run runs
  every check on every file, as the gate did before this task.
  Now: gate-speed-2 R2; gate-speed-3 R5; mutation-scope R36.
- **R2:** Outside a full run, clang-tidy doesn't analyse a C++ source
  again when it was clean the last time with the same key: the source
  after preprocessing, with its line markers and its comments; its
  compiler arguments and the contents of any `--config=` file among
  them; clang-tidy's version; and the configuration clang-tidy uses for
  it. Clean is exit status 0 and nothing on stdout. A source that wasn't
  clean is analysed every time. A full run analyses every source, and
  remembers the clean ones. While every file a clean source's preprocessed
  text came from has the same size and modification time as when it was
  found clean, it isn't preprocessed again. Outside a full run, cppcheck
  keeps what it found in each file between runs (`--cppcheck-build-dir`),
  and GCC's analyzer compiles the C files as many at once as the container
  has processors.
  Now: gate-speed-3 R16.
  Now: lint-test-caches R1.
- **R3:** Outside a full run, a bats file in the gate's `SLOW_BATS` table
  runs only when a changed file matches one of the paths the table gives
  it, the build image's paths (`Dockerfile`, `docker/`), or the bats file
  itself; the gate names each one it leaves out. Every other bats file
  runs in every run that runs the tests. A full run runs every bats file.
  Now: gate-speed-2 R2; gate-speed-3 R1; mutation-scope R36.
- **R4:** Outside a full run, a unit test program runs only when it, or a
  file it reads, changed since it last passed. The coverage floors are
  checked against every program's counters, those of the programs that
  ran in this run and the last passing run's of the others: each program
  writes its coverage to `<program>.cov.json` when it runs, a program
  without one runs again, and the report merges the files of the current
  programs. A coverage report whose files, configuration and gcovr
  version are the same as when it last passed isn't made again: its
  output is printed again. A full run runs every program and makes every
  report.
  Now: lint-test-caches R8, R9.
- **R5:** Outside a full run, the secrets scan reads the changed files,
  with their paths, so the config's allowlist matches as in a scan of
  the tree. A full run scans the whole tree.
- **R6:** Outside a full run, ShellCheck checks the changed shell files
  and every shell file joined to one of them by `source` lines or
  ShellCheck `source=` directives, in either direction and through any
  number of files. A full run checks every shell file.
  Now: lint-test-caches R14.
- **R7:** The gate starts its background checks, the bats files and the
  secrets scan, at the start of the run, beside clang-tidy and the unit
  tests: measured on a one-file C++ change, starting them after the
  foreground checks made the run 16.1 minutes instead of 13.5.
  Now: mutation-scope R36.
- **R8:** The checks that run through the gate's `dev` helper run by
  `docker exec` in the gate container, each with a scratch `TMPDIR` of
  its own, removed after it. The gate starts the container when it is
  missing, stopped, on another image than the checkout's build image, or
  mounting another folder. The tests and the checks that need the build
  objects volume run in a new container each, as before. `make clean`
  and `scripts/prune-checkouts.sh` remove the gate container, before
  the image it runs.

- **R9:** `scripts/test-one <test>...` runs only the tests named, in the container and with the build objects
  volume the gate's tests use: a bats file; a Python test file or folder
  under pytest; a test program; a C or C++ source, for every test program
  that compiles it; or a header, for every test program whose objects
  include it in the gate's last build. It builds its programs in
  `build/obj/tests/one-<checkout id>` and writes no pass marker or
  coverage report. With no test it lists the test programs; a test it
  can't place fails with status 2 and says why. It fails when any test
  fails, after running the rest.
  Now: mutation-scope R36.

- **R10:** The gate's and `scripts/test-one`'s containers compile test
  objects through `ccache`, with the cache in the volume
  `myfoss-os-ccache`, shared by every checkout and removed by no `make`
  target. A linked worktree's gate tests are built in
  `build/obj/tests/gate`; the main checkout's keep their folder named by
  the checkout's id.
- **R11:** The gate runs its slow bats files' jobs first. It runs
  `make_noop_build` as two shards at once, each in a container of its
  own, with its working tree in memory; together the shards run each of
  its tests once. With `BATS_SHARD` unset every test of a file runs, and
  with a value other than `k/N`, k from 1 to N, every test fails.
  Now: gate-speed-3 R2; mutation-scope R36.
- **R12:** The audit's `c mutation tests` (test-scaffolding R17) doesn't
  mutate a program again while nothing its result depends on changed
  since it passed: the built program, the test data it reads, Mull's
  config, plugin and version, the timeout, the minimum score, the source,
  the equivalent-mutant list and the scorer. It prints the result lines it
  printed then, so R29 of test-scaffolding still holds, and names each
  program it didn't mutate on stderr. A program that fails is mutated
  again on the next run.
  Now: gate-speed-3 R12.
- **R13:** The audit's `shell coverage` (test-scaffolding R16) runs each
  bats file under kcov in a container of its own, up to six at once, the
  slow files first, with `smoke_test.bats` split into three shards as R11
  splits a file. It merges their reports with `kcov --merge` into the one
  report R16 names, and its summary line counts the same lines as one kcov
  run over every file. It fails when any container fails.
  Now: mutation-scope R26, R36.
- **R14:** The audit's `gate` check runs the gate in full,
  `scripts/check --all`, as it did before this task.
  Now: gate-speed-3 R19.
- **R15:** Every container the project starts has a name that says why it
  exists: `myfoss-os-<tool>-<purpose>-<detail>-p<pid><suffix>`. The tool
  is `make`, `check`, `audit`, `test-one`, `seed-vendor` or
  `smoke-display`; the purpose is the make target, or the check the
  container runs for, such as `shell-tests` or `c-mutation-tests`, and is
  left out where there is none; the detail, where one tool starts several
  containers for one purpose, names which, such as a bats file and its
  shard (`smoke_test-2of3`) or a test program. Each part is lower case,
  with any run of other characters than letters, digits, `_` and `.` as
  one `-`, and `+` as `p`. The pid is the starting process's, so two runs
  at once never share a name, and the suffix is the checkout's
  (`checkout-suffix.sh`), last, so `prune-checkouts.sh` still tells a
  worktree's containers by it, and a main checkout's name never ends like
  one. The gate's long-lived container keeps its name,
  `myfoss-os-gate<suffix>` (R8).
  Now: mutation-scope R36.

## Qualities

- **Q1:** A commit run on a commit that changes one C++ source finishes
  in under 10 minutes on a warm checkout.
- **Q2:** Every check a commit run narrows still fails on a planted
  problem in a changed file, and a full run still runs it on every file.
  Now: gate-speed-3 R1.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-30 | R1, R3 | A static run also runs the static bats files. | gate-speed-2 R2: they were the checks most often failing a commit's first gate run. |
| 2026-12-05 | R3, R8, R9, R11, R13, R15 | Read as two-instances says: R8's new container per test and per check that needs the build objects volume, and its gate container, by R2 and R5; R13's container per bats file by R29; R15's container names by R2, R5 and R35; R9's "container and build objects volume" as the checkout instance and its build tree; R3's "every other bats file" and R13's bats files without `tests/host/` and the sandbox tests' folder, which R25's `sandbox` check runs in the full run only; R11's container of its own for each `make_noop_build` shard by R5 and R19, each shard a step with its own `/tmp`. | two-instances R43. |
| 2026-12-05 | R13 | `smoke_test.bats` runs as six shards in the audit's coverage and the gate, not three. | two-instances R43 (R49). |
| 2026-12-10 | R1, R2, R3, R11, R12, R14, Q2 | Each gains `Now: gate-speed-3 R<n>.`: R1 (R5, `--only`), R2 (R16, clang-tidy in a child worktree), R3 (R1, heavy bats files), R11 (R2), R12 (R12, the inputs-keyed mutation pass), R14 (R19, the full-run pass), Q2 (R1). | gate-speed-3 R26. |
| 2026-12-12 | R13 | R13 gains `Now: mutation-scope R26.` (the audit no longer runs shell coverage) | mutation-scope R27 |
| 2026-12-13 | R1, R3, R7, R9, R11, R13, R15 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R2, R4, R6 | Each gains a `Now:` line naming lint-test-caches. | lint-test-caches R24. |
