# Design: gate-speed

## Kind of software

Build and test tooling: the gate's Bash, one new POSIX sh script, the
Makefile's test targets and the pruner. Nothing under `src/`, `tools/` or
`vendor/` changes.

## Approach

Each slow check keeps its tools and rules, and learns what a change could
affect, in the narrowest place that knows it:

- **R1:** `read_mode` sets `GATE_MODE` (commit, all, static); every
  narrowed check reads it.
- **R2:** `scripts/tidy-cached.sh` wraps each clang-tidy run. The key is a
  SHA-256 of `clang++ -E -CC` output (line markers and comments kept), the
  arguments, any `--config=` file, `clang-tidy --version` and
  `--dump-config`. A clean run leaves an empty file named by its key in
  `TIDY_CACHE`, `/os/build/obj/tidy-cache`, so each checkout has its own.
- **R3:** the `SLOW_BATS` table, in `scripts/check`, names the three slow
  bats files and the pathspecs each reads; `select_bats` asks git whether
  a changed file matches.
- **R4:** each test program gets a marker, `<program>.passed`, touched when
  it passes. The run loop skips a program whose marker is newer than the
  program and than `test-data.sum`, a hash of every file a program may
  read, installed only when it changes. A program deletes its own
  counters before it runs, and the pruner keeps the counters of kept
  objects, so gcovr reads this run's counters for the programs that ran
  and the last pass's for the rest. The `coverage` macro keys each gcovr
  report on the path and time of every counter and note file, `gcovr.cfg`,
  gcovr's version and its options, and prints the kept report of a pass
  with the same key instead of reading them again: the C++ report alone
  took 4.7 minutes. `TEST_ALL` runs and zeroes them all.
- **R5:** the changed files are copied, with their paths, into a scratch
  folder, and gitleaks scans it from inside, with the repository's config.
- **R6:** `shell_lint_files` walks the source lines both ways from the
  changed shell files, matching a file name in a `source`, `.` or
  `shellcheck source=` line, until nothing joins.
- **R10:** `ccache` is in the image; `dev_obj` mounts the shared volume and
  sets `CCACHE_DIR`, and the Makefile prefixes each test object's compile
  with `TEST_LAUNCHER`, `ccache` when `CCACHE_DIR` is set. Measured in the
  image: an object compiled to another folder comes from the cache, except
  a coverage object, whose counters' path is built in, so ccache keys it on
  its folder. Hence one folder name, `gate`, for every linked worktree.
  Not chosen: copying the main checkout's objects into a new worktree, as
  make would rebuild them anyway, its freshly checked-out sources being
  newer than any copy.
- **R11:** `bats_jobs` turns the chosen bats files into jobs, slow files
  first, and `BATS_SHARDS` and `BATS_DOCKER_OPTIONS` give a file shards
  and container options; each job's container gets `BATS_SHARD=k/N`, 1/1
  for a whole file. `tests/scripts/shard.bash`'s `skip_outside_shard`,
  first in a file's `setup`, skips every test but every Nth from the kth.
  Every job has options, as BSD `xargs` drops an empty argument. Measured
  2026-11-25, `make_noop_build` alone: 348 s whole on the disk; four
  shards on the disk 275 s, each test 2.7 times slower, as every test
  copies a 1.3 GB template; with the tree in memory and the template on
  the disk, two shards 188 s and four 163 s, about 1.3 GB of memory each.
  Two chosen, as Docker's VM has 8 GB beside the unit tests and QEMU.
  Not chosen: `bats --jobs`, which needs GNU parallel, and in one
  container its tests' shared tree path would clash.
- **R12:** `MULL_PROGRAM` also builds the program's `test-data.sum`, then
  keys the result on the config key, the timeout, the minimum, the
  source, the scorer's git hash (from the host, so the runner's container
  never names the scorer) and the bytes of the built program, the test
  data and the equivalent-mutant list. A record in
  `mull-passed-<id>/<program>` of the build volume, the key and the result
  lines, which `MULL_SCORE` writes when the program passes and removes
  when it fails, lets it print `unchanged` and those lines instead of
  running Mull. Measured 2026-11-25 on the toolkit-demo tree: the audit
  took 3.8 h, 2.5 h of it C mutation testing (183 programs; the process
  helper's `test_process_ops` alone 38 min), and Python's mutation tests
  42 s, as they already cover only the modules changed since the base
  branch. Not chosen: mutating only the programs whose sources differ
  from the base branch, as R18 of test-scaffolding mutates every line,
  and a test or data change can change a score.
- **R13:** `coverage_jobs` prints a shard, a part folder under
  `build/coverage/shell-parts/` and a bats file for each container, the
  files in `COVERAGE_SLOW` first; `shell_coverage` runs them through
  `xargs -P 6`, as the gate's `bats_in_parallel` does, then
  `kcov --merge` writes `build/coverage/shell/` and the summary reads its
  `kcov-merged/coverage.json`. `smoke_test.bats` calls R11's
  `skip_outside_shard`, as its 174 tests each make their own folder.
  Measured 2026-11-25: one kcov run over the 56 files took 33.3 min, and
  the files run singly 34.8 min, `smoke_test` 20.3, `make_noop_build`
  7.4 and `make_test_cache` 3.0. Merging the 56 single reports gave the
  one run's figures exactly, 1,867 of 2,530 lines and each script's own.
  The run now takes 10.1 min. Not chosen: leaving out `make_noop_build`
  and `make_test_cache`, which cover no line of `scripts/` (their scripts
  run under `sh` from `make`, which kcov can't trace), as R16 of
  test-scaffolding fails the check when a test fails; and keeping each
  file's report while its inputs are unchanged, as a key would need
  every path a test reads.
- **R14:** `main` calls `scripts/check --all`. Plain `scripts/check`
  became a commit run with R1, which would have narrowed the audit's
  gate to what changed since the base branch.
- **R15:** `scripts/container-name.sh` forms every name; the gate's and
  the audit's `check` and `background` set a local `CHECK_NAME`, which
  the functions they call see, so `dev_obj`, `dev`, `dev_offline` and
  each `docker run` name their container after the check without being
  told it, and `run_name` adds the tool, the pid of the run and the
  suffix. Two containers start at once within a run only in the bats and
  coverage jobs, whose names carry the file and shard, and for mutation
  testing `CONTAINER_DETAIL` adds the program, so a run never repeats a
  live name; one name used twice in a row is safe, as `docker run --rm`
  returns only once the container is removed. The Makefile forms the
  same names itself, with `$@` and the recipe's `$$`. The pid goes before
  the suffix, with a `p`: after it, a worktree's names would no longer
  end in its suffix, and `prune-checkouts.sh` would remove them while they
  run; bare, a six-digit pid would read as a suffix. Not chosen: Docker's
  labels, which `docker ps` doesn't show by default.
- **R9:** `scripts/test-one` sorts its arguments by kind and sends each
  kind to its runner; the Makefile's `_print-test-programs-of` finds the
  programs that compile a source from `test_sources`, and `_test-one`
  builds and runs programs with no pruning. A header is found in the
  gate's `.d` files, as only a build knows which programs include it. A
  test function can't be picked alone: each program's `main` calls its
  tests in turn. There's no `make test-one`: the README keeps no public
  `make test` (filesystem-hierarchy's design), so the script is the one
  way in.
- **R8:** `dev` runs `docker exec` in `myfoss-os-gate$S`, which
  `gate_container` checks once per run, and again after the image build.

Alternatives considered:

- **clang-tidy's cache:** ctcache. Not chosen: its only release (1.2.0,
  2025) hashes preprocessed output without line markers (the fix, pull
  request #107, is unreleased), it doesn't hash comments by default, and it
  brings Flask and requests into the image. The `.d` header lists were the
  other option. Not chosen: they say nothing about flags, the clang-tidy
  configuration or the tool's version.
- **Which slow bats files to narrow:** only the three that take over a
  minute (smoke test 16.5 min, no-op build 8.7 min, test cache 2.8 min,
  measured 2026-11-24). The other 44 take 35 seconds or less, together
  about a minute six at a time. `make_noop_build` reads `src/` less the
  parts its stand-ins replace: its `setup_file` copies `src/` and runs
  them on the copy, and each test works in a copy of that, so those parts
  are left out with git's `:(exclude)` pathspecs. `noop_stand_ins.bats`
  keeps that list from going stale in the unsafe direction: it runs the
  stand-ins on two copies of `src/`, one with every left-out file
  overwritten, and fails unless they come out the same; it also fails when
  `setup_file` stops running one of them, or a test reaches the checkout
  for anything but its scripts. Planted faults (a path no stand-in
  replaces, a stand-in that keeps its folder, one not run) each failed it.
  `make_test_cache`
  builds programs of the init, the sandbox and our libudev only, so it
  takes those bundles' folders. A test in `check_bats_selection.bats`
  fails when a slow bats file names a bundle, script, tool or `gcovr.cfg`
  outside its paths, so a table that falls behind its test is caught; it
  first caught `make_noop_build`'s use of `scripts/check-lines.sh`.
- **Unit test markers as make targets:** not chosen. `make -j` would run
  the programs at once, which share one `TESTDIR` and include timing
  tests. The loop stays sequential, as before.
- **The secrets scan of staged changes** (`gitleaks git --staged`): not
  chosen, as the gate checks unstaged and new files too.
- **Lock between two gate runs in one checkout:** none. They share the
  container; a run that rebuilt the image replaces it, and the other's
  next `docker exec` fails, loudly.

- **Unit test runs, measured 2026-11-24, cold:** the sanitizer programs'
  run 4 minutes, the C++ coverage build 21 minutes, its run 1.8 minutes,
  the C++ coverage report 4.7 minutes, pytest 1 second.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Gate (`read_mode`, `runs_tests`), Tests (`check_mode.bats`) |
| R2 | `tidy-cached.sh`, Gate (`cxx_lint_group`), Tests (`tidy_cached.bats`, `check_cxx.bats`) |
| R3 | Gate (`SLOW_BATS`, `select_bats`), Tests (`check_bats_selection.bats`, `noop_stand_ins.bats`) |
| R4 | Makefile (`run_tests`, `test-data.sum`, `_prune-tests`), Gate (`unit_tests`), Tests (`make_test_cache.bats`, `check_cxx.bats`) |
| R5 | Gate (`secrets_scan`), Tests (`check_changed_only.bats`) |
| R6 | Gate (`shell_lint_files`, `shell_lint`), Tests (`check_changed_only.bats`) |
| R7 | Gate (`main`), measured |
| R9 | `scripts/test-one`, Makefile (`_test-one`, `_print-test-programs-of`), Tests (`test_one.bats`, `make_test_cache.bats`) |
| R10 | Dockerfile, Gate (`dev_obj`, `gate_test_folder`), Makefile (`TEST_LAUNCHER`), Tests (`check_cxx.bats`, `make_test_cache.bats`) |
| R11 | Gate (`BATS_SHARDS`, `BATS_DOCKER_OPTIONS`, `bats_jobs`, `bats_in_parallel`), `tests/scripts/shard.bash`, Tests (`check_bats_jobs.bats`) |
| R12 | Audit (`MULL_PROGRAM`, `MULL_SCORE`, `c_mutation_tests`), Tests (`audit.bats`) |
| R13 | Audit (`COVERAGE_SLOW`, `coverage_jobs`, `shell_coverage`), `coverage_summary.py`, `tests/scripts/shard.bash`, Tests (`audit.bats`, `coverage_summary.bats`, `smoke_test.bats`) |
| R14 | Audit (`main`), Tests (`audit.bats`) |
| R15 | `container-name.sh`, Gate (`run_name`, `check`, `background`, `bats_file_jobs`, `dev_obj`), Audit (`run_name`, `check`, `coverage_file_jobs`, `c_mutation_tests`), `scripts/test-one`, Makefile (`container_name`), `seed-vendor.sh`, `smoke-display.sh`, README, Tests (`container_name.bats`, `check_container_names.bats`, `check_bats_jobs.bats`, `test_one.bats`, `audit.bats`, `make_targets.bats`, `seed_vendor.bats`, `smoke_display.bats`) |
| R8 | Gate (`gate_container`, `dev`), Makefile (`clean`), Pruner, Tests (`check_gate_container.bats`, `make_targets.bats`, `prune_checkouts.bats`) |
| Q1, Q2 | Measured and planted by hand; see the change log |

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-25 | Gate, Audit, Makefile, Scripts, README, Tests | Every container the project starts is named for why it exists (R15), as `myfoss-os-<tool>-<purpose>-<detail>-p<pid><suffix>`. | The user asked to tell from a container's name why it exists, as Docker's own names say nothing. |
| 2026-11-25 | Gate | Measured again at `ee390d2`, warm, in a worktree: the same commit run, one comment added to `src/services/org.solibre.config/core/client.cc`, 4.5 min, so Q1 is met. The unit tests took 2.8 min, the shell tests 57 s beside them and clang-tidy 55 s; the three slow bats files were skipped, as nothing they read changed. | Measuring Q1 after the speed options of R2 to R4, R11 to R13. |
| 2026-11-25 | Audit, Tests | The audit's shell coverage runs its bats files six at once, `smoke_test` in three shards, and merges their reports (R13): 33.3 min to 10.1 min, with the same figures. | The user chose speed option 8, after timing each bats file under kcov. |
| 2026-11-25 | Audit, Tests | The audit's gate runs in full again (R14). | Found while timing the audit's shell coverage for speed option 8. |
| 2026-11-25 | Audit, Tests | The audit's C mutation testing keeps a passed program's result while nothing it depends on changed (R12); a real run of two programs mutated both, then neither. Measured the audit: 3.8 h, 2.5 h of it Mull. | The user chose speed option (f), after timing the audit. |
| 2026-11-25 | Gate, Tests | `make_noop_build` runs as two shards at once with its tree in memory, 348 s to 188 s alone, and the slow bats files start first (R11). | The user chose speed option (d), after a look at its shared state. |
| 2026-11-25 | Gate | Measured: a new worktree from `2abd4f6`, with the shared compiler cache filled by the gate-speed worktree, took 2 s to build its image, 75 s to fill its vendor volumes and 13.7 min for its first unit-test run, every one of its 8,893 compiles a cache hit, against about an hour before R10. | To check R10. |
| 2026-11-25 | Gate, Tests | `make_noop_build` leaves out the parts of `src/` its stand-ins replace, so a commit that changes only those no longer runs its 8.7 minutes; `noop_stand_ins.bats` guards the list. | The user chose speed option (e), with a test that keeps the list from drifting. |
| 2026-11-25 | Makefile, `tidy-cached.sh`, Gate | Per-program coverage files merged for the report: on the same counters the merged figures equal one report's (C 985/1199, C++ 10943/13159), the merge takes 5 s against 264 s, and a change to one C++ test took the unit tests 26 s. clang-tidy's files check, cppcheck's build folder (18.6 s to 3.7 s) and the analyzer run in parallel. | The user chose speed options (a) and (b). |
| 2026-11-25 | Gate, Tests | `make_test_cache` takes the init's, the sandbox's and our libudev's folders instead of all of `src/` and `tests/`; `make_noop_build` also takes `scripts/check-lines.sh`; a test checks each slow file's paths against what it names. | The user chose the narrower paths with a guard. |
| 2026-11-25 | Gate | Measured, warm, in a worktree: a full run 43 min; a commit run on one comment added to `src/services/org.solibre.config/core/client.cc` 13.5 min (the shell tests 10.5 min beside the unit tests 9.4 min, clang-tidy 1.8 min); the unit tests with nothing changed 11 s; the background checks started after the foreground ones, 16.1 min, so they stay at the start (R7). Q1 is not met: a change under `src/` runs the no-op build and test cache bats files, and a rerun C++ program makes the C++ coverage report again (4.5 min). Q2: a commit run with a failing assertion and a naming breach in `test_backoff.cc`, a ShellCheck problem in `scripts/imports-lib.sh` and a token in a new file failed the tests, the C++ lint, the shell lint and the secrets scan. | Measuring Q1, Q2 and R7. |
| 2026-12-13 | Change log | Paths moved by source-layout. | source-layout R14. |
