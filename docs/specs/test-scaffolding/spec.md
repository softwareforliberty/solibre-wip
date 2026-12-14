# Spec: test-scaffolding

## Summary

Five pieces of test scaffolding that earlier reviews deferred
(`.vibes/filesystem-hierarchy/review/rebuild-1/test-reviewer.md` findings
8, 10, 11 and 12, as numbered in that round's `responses.md`, and
`.vibes/blockdev-failed-path/review/rebuild-1/resource-leak-reviewer.md`
finding 1):

1. Tests that `boot_run` and `session_run` run their step tables in order
   and stop where they should.
2. The gate's line rules (R9 paths, R12 privileges, `class/block`) move
   into their own script, with a bats test.
3. `tools/pathgen/tests/test_cli.py` checks render-before-write without faking
   an error the real code can't raise.
4. `scripts/audit` measures shell-script coverage with kcov and
   mutation-tests the C with Mull, and the C tests gain the cases
   that bring each program to Mull's bar.
5. The C `sys/` test programs remove their scratch trees.

The developers who run `scripts/check` and `scripts/audit` use the result.
Nothing a booting machine does changes.

## Scope

**In scope:**

- Tests and fakes under `tests/`, new C test cases (R27) and the
  equivalent-mutant list (R28) included, `scripts/check`, `scripts/audit`,
  new scripts under `scripts/`, the `Dockerfile`, a new root `mull.yml`,
  and `.gitignore` if a new output needs it.
- The `Makefile`, only to gain a `TEST_CC` variable (the compiler and
  any extra flags), a `TEST_PROGRAMS` list, a target that builds the C
  test programs, all or one, without running them, and a target that
  prints each program with its R18 source. One rule builds each test
  program, for `_c-tests` with GCC and for the build-only target with
  `TEST_CC`: one compile per source into an object under `TEST_OBJ`, a
  folder that persists between runs (R30), then a link, with the same
  flags and source lists for both, as Mull needs (C guide). A `_prune-tests`
  target drops what a run must not reuse (R31).
  The audit builds each R17 program on its own through this target,
  never with its own compile lines, and gives it R18's source filter in
  a Mull config it writes to its temporary folder (R20), from the root
  `mull.yml` plus that program's source, named with `MULL_CONFIG`.

**Out of scope:**

- Any file under `src/`, `tools/` or `vendor/`.
- Mutation testing of shell scripts (universalmutator) and of anything
  but the C sources R18 names.
- A coverage floor for shell scripts (R16).
- The other deferred findings of those rounds.

## Definitions

- **Gate:** `scripts/check`. **Audit:** `scripts/audit`.
- **Fakes:** the fake `sys/` edges in `src/commands/org.solibre.init/tests/fakes/`.
- **Event order:** the order, relative to each other, in which a step run
  against the fakes prints console lines, reads a file (`files_read`),
  lists a folder (`files_names`), and makes each call `fake.calls`
  records (mounts, folder creation, moves, deletion, switch, exec, opening
  the consoles).
- **Gate's bats files:** every `*.bats` file the gate runs: tracked or
  untracked and not ignored, outside `tests/build/`.
- **Base branch:** `master`, the audit's `BASE_BRANCH`. The C mutation
  check doesn't use it: it mutates every line of the R18 sources.
  Now: mutation-scope R1, R13.
- **Scratch tree:** the folder a `sys/` test program makes with
  `scratch_enter`, and everything in it.
- **Old spec:** `docs/specs/filesystem-hierarchy/spec.md`.

## Requirements

### Step order

Each test starts from a run whose edition id and partition devices are
empty, so the lines printed show that the earlier steps ran.

- **R1:** For `boot_run`, with every step scripted to succeed and
  `pid1_exec` failing with `-ENOENT`, a test checks that the event order
  is exactly:
  1. the devtmpfs, proc and sysfs mounts, then opening the consoles;
  2. reading the kernel command line, then
     `early boot for edition dev`;
  3. `boot loader entry: dev.efi`;
  4. `main partition: vda2`;
  5. mounting `/virtual/devices/vda2` at the staging place;
  6. mounting the edition image, then
     `mounted edition dev (erofs, read-only) at /system/current`;
  7. mounting the boot partition;
  8. the five library folders, in old spec R26's order;
  9. the runtime tmpfs mount, then the `machine` and `users` folders;
  10. `switching to the main partition`, the four moves (devices,
      processes, kernel, runtime), the deletion, the switch and the exec.

  The run ends in the boot failure `cannot run <edition init>: No such
  file or directory`, with the path the existing switch test expects, and
  `pid1_finish` never runs. Each call appears in the text `fake.calls`
  already records for it.
- **R2:** For `boot_run` with the main partition's mount failing with
  `-EIO`, a test checks that the event order is R1's items 1 to 4 and
  then that mount, and nothing after it; that the boot failure is
  `cannot mount vda2 at /: Input/output error`; and that `pid1_finish`
  never runs.
- **R3:** For `session_run`, with `poweroff` asked for, every step
  scripted to succeed and the write probe refused with `-EROFS`, a test
  checks that the event order is exactly: reading the kernel command
  line; for `/`, `/library` and `/virtual/runtime` in turn, listing the
  folder then printing its listing line; reading the mount table, then
  one `mount` line per entry in table order; `write to /system/current
  refused: Read-only file system`; `booted Solibre dev on Linux <release>
  <machine>`; `powering off`. There is no boot failure, and
  `pid1_finish` runs exactly once.
- **R4:** For `session_run` with the mount table failing to read with
  `-EIO`, a test checks that the event order ends at reading the mount
  table, the boot failure is `cannot read
  /virtual/processes/self/mounts: Input/output error`, and `pid1_finish`
  never runs.
- **R5:** Swapping any two adjacent entries of either `STEPS` table
  (`early-boot-steps.c`, `edition-init-steps.c`), or deleting any one
  entry, makes at least one R1 to R4 test fail. Acceptance: each such
  edit, made by hand, fails `make _c-tests`.

### Line rules

- **R6:** A script `scripts/check-lines.sh` checks the lines of the files
  it's given against one rule, as in Interfaces. No other script under
  `scripts/` holds the R9 or R12 regex or checks for `class/block`, and
  `scripts/check` has no `forbid_lines` or `forbid_recipe_lines`
  function.
- **R7:** The gate runs its checks `r9 makefile paths`, `class/block only
  in blockdev.c` and `r12 recipe privileges` through `check-lines.sh`,
  under those names and on the same files as today (`r12` on
  `Makefile`).
- **R8:** Rule `r9` matches any line, comments included, that matches
  the old spec's R9 pattern. Acceptance: it matches `/system/x`,
  `system/`, `$(OBJ)/volumes`, `x/users/` and `# see /library/logs`, and
  doesn't match `/opt/systemd-boot-x64`, `systemd/`, `/usersx`,
  `my-library/` or `$(SOLIBRE_PATH_SYSTEM)`.
- **R9:** Rule `r12` matches only recipe lines, those that start with a
  tab, that contain `--privileged`, `--cap-add`, `--device`, or the word
  `mount` or `losetup`, including as the recipe's first word. As today,
  a lowercase letter, `_` or `-` next to it makes it part of a longer
  word; any other character, or the line's end, bounds it.
  Acceptance: it matches `\tdocker run --privileged x`, `\tmount -o loop
  a b`, `\tlosetup -f` and `\tsudo mount a b`, and doesn't match `# mount
  in a comment`, ` mount` (space-led), `\tumount a`, `\tfoo_mount`,
  `\tdocker run --mount x` or `\t$(MOUNT)`.
- **R10:** Rule `class-block` matches any line containing the text
  `class/block`. Acceptance: it matches `"/class/block"` and not
  `class_block`.
- **R11:** A file that can't be read is an error (exit 2), never a pass,
  even when other files are clean.
- **R12:** `tests/scripts/check_lines.bats` tests R8 to R11, the usage
  error, the `<file>:<line number>:<line>` output in file then line
  order, the mix of a matching file and an unreadable one, and exit 0
  with no output when no file is given, each acceptance example as its
  own case, and runs in the gate.
  Now: mutation-scope R36.

### Python render-before-write test

- **R13:** `tools/pathgen/tests/test_cli.py` replaces
  `test_both_outputs_are_rendered_before_either_is_written` with a test
  that lets the real `render.render_make` run and checks, at the moment
  it's called, that the header and the fragment still hold their old
  content; then that the run exits 0 and both are replaced. No test in
  the file replaces a pathgen function with one that raises.
  Acceptance: with `_write(header, header_text)` moved above the
  `render.render_make(entries)` call in `tools/pathgen/__main__.py`, the
  test fails; with the code as it is, it passes.

### Shell coverage

- **R14:** The audit runs a check named `shell coverage` that runs the
  gate's bats files under kcov in the build image, measuring only the
  scripts under `scripts/`.
  Now: mutation-scope R26, R36.
- **R15:** The tests of the POSIX sh scripts (`check-kconfig.sh`,
  `install-if-changed.sh`, `mkdisk.sh`) run each script as
  `"${TEST_SHELL:-sh}" scripts/<name>`. The coverage run sets
  `TEST_SHELL=bash`; the gate leaves it unset.
  Now: mutation-scope R26.
- **R16:** The check writes kcov's HTML report to
  `build/coverage/shell/`, replacing any earlier report, and on success
  prints the summary line in Interfaces. It fails only when a test fails
  or kcov can't run; no coverage figure fails it.
  Now: mutation-scope R26.

### C mutation testing

- **R17:** The audit runs a check named `c mutation tests` that, in the
  build image, runs Mull over the C test programs `_c-tests` builds, each
  with the arguments `_c-tests` gives it. If the programs can't be
  listed, none is listed with an R18 source, or Mull can't build or run
  a program (a compile error, or the unmutated program failing), the
  check fails. A program that passed, with nothing its result depends on
  changed since, keeps that result without running Mull (gate-speed R12).
  Now: mutation-scope R1, R13.
- **R18:** Each program's mutants come from every line of its own source,
  not only those changed since the base branch: `src/commands/org.solibre.init/core/<m>.c` for `core/test_<m>.c`,
  `sys/<e>.c` for `sys/test_<e>.c`, and `steps/<s>.c` for
  `steps/test_<t>.c`, where `<t>` is `<s>` with `-` as `_`. No file under
  `tests/` and no source without such a test program is mutated.
- **R19:** The check fails when any program's mutation score is under
  80%. The score is the share of the program's counted mutants that are
  killed: a mutant survives when Mull reports it survived or not
  covered, and is killed on any other result; every mutant is counted
  unless R28 excludes it. A program with no counted mutants passes. The
  check prints its result lines (Interfaces): each program's score, and
  each counted surviving mutant as `<source>:<line>:<column>: <mutator>`,
  `<source>` relative to the repository and `<mutator>` Mull's mutator
  id, such as `src/commands/org.solibre.init/core/path.c:18:8: cxx_lt_to_le`.
- **R20:** Mull's report and each program's scratch files go to a temporary
  folder in the container, fresh for each run; the check leaves no file in
  the repository. The programs' objects are not temporary: they build into
  `build/obj/tests/mull-<id>` in the `myfoss-os-build-obj$S` volume, so later runs
  reuse them (R32). The containers that run the programs and the listing
  are read-only, `--network none`, with `--cap-drop ALL` and
  `--security-opt no-new-privileges`, adding back only `CHOWN`, `SETUID`,
  `SETGID`, `DAC_OVERRIDE`, `FOWNER`, `NET_ADMIN`, `MKNOD`, `SETPCAP` and `KILL`,
  which the sys tests' root path needs (a real run failed without each of the
  first five; the device helper's lookup test makes device nodes, each helper's
  privileges test drops the bounding set, and init's sweep test ends a
  stopped child of another user); `audit.bats` shows the flags.
  Now: mutation-scope R36.
- **R27:** After this task `c mutation tests` passes: the rebuild adds
  cases to the C test programs (and to the fakes, where a case needs a
  result they can't script yet) until each R17 program scores at least
  80%, keeping the spike's killing cases. The spike's first scores are the
  starting point: `core/test_efivar` 72%, `core/test_listing` 78%,
  `core/test_mounttab` 76%, `sys/test_blockdev` 71%, `sys/test_files`
  73%, `steps/test_early_boot_steps` 76%, `steps/test_edition_id` 50% and
  `core/test_path` 80%. A counted survivor in a program that scores at
  least 80% needs no case; the check prints it as a result line. Each new
  case checks an output, return value or event that the
  mutant changes, not only that its line runs, and carries a `Covers:
  test-scaffolding R27` marker. No file under `src/` changes for it (Q1).
- **R28:** A surviving mutant that behaves as the original code does for
  every input the code under test can receive, judged on the built init
  (an equivalent mutant), may be excluded, and only on one of these
  grounds:
  (a) the difference depends only on compile-time constants, such as a
  constant format or count (`early-boot-steps.c:327:25`);
  (b) it depends only on a field or buffer size fixed at compile time
  (`early-boot-steps.c:81:37`, an edition field of 80 bytes);
  (c) the difference could show only if a call to a `noreturn` function
  returned (`early-boot-steps.c:373:23`: `boot_switch_root` always ends
  in `pid1_fail`);
  (d) for every input the mutant gives the same output, return value and
  events, such as changed bits a cast drops.
  A mutant some input could reach with a different behaviour, however
  hard to drive from a test, is never listed: it stays a counted
  survivor. An exclusion is a line in
  `src/commands/org.solibre.init/tests/equivalent-mutants.txt` of the form
  `<source>:<line>:<column>: <mutator>: <reason>`: the mutant as R19
  prints it, then a non-empty reason naming its ground and why no
  behaviour changes. Blank lines and lines starting `#` are ignored. A
  missing file excludes nothing. A line that excludes no surviving mutant
  of an R17 program, including one whose source is no R17 program's
  source and one that repeats an earlier line, prints
  `unused exclusion: <mutant>` and fails nothing. A line of neither form
  fails the check with `equivalent-mutants.txt:<n>: expected
  <source>:<line>:<column>: <mutator>: <reason>`, printed once, before
  any program is mutated, and no result lines are printed.
- **R29:** Two runs of the check on an unchanged tree and base branch
  give every program the same mutants with the same result for each, so
  the same result lines. A mutant whose result differs between runs is a
  defect to fix, in the test or the run's settings, never a tolerance.
  Acceptance: two consecutive runs of the check print the same result
  lines, each program's survivors included.

### Cached test builds

- **R30:** The C test programs are built into `TEST_OBJ`, a folder under
  `build/obj` that persists between runs, which the gate's container gets
  from the `myfoss-os-build-obj$S` volume. The gate's folder is
  `build/obj/tests/gate-<id>`, where `<id>` is the checkout's id
  (`scripts/checkout-id.sh`: different for each path), so checkouts that
  share the volume (those with the same `$S`) never reuse each other's test objects. The init's own
  objects (`build/obj/init`) and `paths.h` are shared, and rebuilt by time. A run with nothing changed
  compiles and links nothing. An edited source recompiles its own object
  only. An edited header, a change to the init's compile flags, to
  `TEST_CC`, to what `$TEST_CC --version` prints (a new build of the
  compiler), to the test flags or to `TEST_CC_KEY` recompiles every
  object of the programs it concerns. Acceptance:
  `tests/scripts/make_test_cache.bats` shows each case.
  Now: mutation-scope R36.
- **R31:** Before `_c-tests` runs its programs, `_prune-tests` deletes every
  coverage counter file (`*.gcda`) under `TEST_OBJ` and everything there
  that belongs to a program no longer in the tree, including the objects
  and `*.gcno` files of a source a kept program no longer compiles, and
  refuses a `TEST_OBJ` that isn't a folder directly under `build/obj/tests`
  (nothing outside it, no `..`, no trailing slash). The coverage figures of a run then
  count that run alone: two gate runs on an unchanged tree print the same
  gcovr totals, and the branch floor (80%) applies to the run's own
  counters, and gcovr reads only `TEST_OBJ`, never the audit's Mull folder
  beside it. The scratch directory the programs write under (`TESTDIR`) is
  still a fresh one each run.

- **R32:** Mull's objects are reused between audits only while they would
  compile to the same thing. The Mull plugin reads the config when it
  compiles (and mutates the whole source, so no diff is involved), so the
  audit passes `TEST_CC_KEY`, a hash of the program's Mull config,
  `mull-runner --version` and the content of
  the plugin named by `-fpass-plugin=` in `TEST_CC`, and an object is rebuilt whenever the key,
  `TEST_CC`, the flags, its source or a header it depends on (R30)
  changes. Two audits on an unchanged tree reuse every object, and print the
  same result lines (R29). The gate's and the audit's folders (`mull-<id>`) are separate,
  as one is built by GCC and the other by Clang. Acceptance:
  `tests/scripts/audit.bats` shows the key and the folders; two consecutive
  audits compile no object the second time.
  Now: mutation-scope R36.

### Tools in the build image

- **R21:** The build image provides `kcov` and `mull-runner`, with the
  Clang and Mull plugin R17 needs, each at an exact version, pinned as
  the Dockerfile pins its other tools: apt packages by version, and
  downloads checked against a SHA-256.
  Now: lint-test-caches R16.
- **R22:** `tests/build/tools.bats` has one case each that runs `kcov
  --version` and `mull-runner --version` and checks the pinned version,
  so the audit's `amd64 tools` check runs them on amd64.
  Now: mutation-scope R36.
  Now: lint-test-caches R16.

### Scratch trees

- **R23:** Each of `sys/test_files`, `sys/test_rootfs` and
  `sys/test_blockdev` removes its scratch tree before it exits, whether
  its checks pass or fail, and also when it exits early through `exit`
  after making the tree. Acceptance: after `make _c-tests TESTDIR=<d>`,
  `<d>` holds no folder whose name starts `files.`, `rootfs.` or
  `blockdev.`; and with each program edited by hand, once so that one
  `CHECK` fails and once with `exit(1)` added after `scratch_enter`, the
  program fails and `<d>` still holds no such folder.
- **R24:** Removal never follows a symbolic link: it removes the link
  itself, and a target outside the tree is left alone.
- **R25:** If the tree can't be fully removed, the program prints
  `cannot remove <path>: <strerror>` for the first path it couldn't
  remove and exits 1, even when its checks passed. Acceptance: with a
  program edited by hand to `chmod 0500` a folder holding a file in its
  tree, and run as a non-root user, it prints `cannot remove <that
  file>: Permission denied` and exits 1.
- **R26:** The three programs share one cleanup, in
  `src/commands/org.solibre.init/tests/sys/scratch.h`.

## Interfaces

```text
scripts/check-lines.sh <rule> [<file>...]
```

| Rule | Lines checked | Matches |
| --- | --- | --- |
| `r9` | every line | the old spec's R9 extended regex |
| `r12` | lines starting with a tab | R9 of this spec |
| `class-block` | every line | the text `class/block` |

- Exit 0: no checked line matches, including when no file is given.
  Prints nothing.
- Exit 1: prints each matching line to stdout as
  `<file>:<line number>:<line>`, in file then line order.
  Now: source-layout R24: a rule may check the paths it is given, reading no
  file, printing each matching path as <path>: <message>.
- Exit 2: no rule or an unknown rule prints
  `usage: check-lines.sh r9|r12|class-block [<file>...]` to stderr; a
  file that can't be read prints `check-lines.sh: cannot read <file>` to
  stderr (R11). A file that can't be read gives exit 2 whatever else
  matches; the matching lines of the other files are still printed as
  for exit 1.

The audit's `shell coverage` check, on success, prints after its `ok:`
line:

```text
  shell coverage: <percent>% of <total> lines; report: build/coverage/shell/index.html
```

`<percent>` has one decimal place and `<total>` is the number of lines
kcov instrumented.
Now: mutation-scope R26.

The audit's `c mutation tests` check prints its result lines after its
`ok:` line when it passes, and within its failure output when it fails:

```text
  <program>: <score>% of <counted> mutants (<excluded> excluded)
  <source>:<line>:<column>: <mutator>
  unused exclusion: <source>:<line>:<column>: <mutator>
```

For each program, in `TEST_PROGRAMS`' order, its score line,
then its counted survivors in line, column then mutator order, then the
`unused exclusion` lines for its source, in file order; after all
programs, the `unused exclusion` lines naming no program's source, in
file order. `<program>` is the program's path under
`src/commands/org.solibre.init/tests/`, such as `core/test_path`. `<score>` is the
killed share of counted mutants, to one decimal place, rounded down, so
a printed score of `80.0` or more meets R19's bar and one under it
fails; with no counted mutants it is `100.0`. `ok:`, `==>` and
`Failed:` lines are unchanged.

## Quality requirements

- **Q1:** No file under `src/`, `tools/` or `vendor/` changes, so the
  boot is unchanged; the audit's `smoke test` passes.
- **Q2:** Every existing step test keeps its expected `fake.said`,
  `fake.calls` and `fake.message` text unchanged.
- **Q3:** The gate runs neither kcov nor Mull, keeps every check it has
  under its name, and passes; no floor (gcovr branch 80%, Python coverage
  80%, Python mutation 80%) is lowered.
  Now: mutation-scope R24.
- **Q4:** The image builds, and `kcov` and `mull-runner` run, on
  `linux/arm64` and `linux/amd64`.
  Now: lint-test-caches R16.
- **Q5:** After a full audit, `scripts/check` still passes and `git
  status` shows no new or changed file.

## Constraints

- C99 tests in the style of `src/commands/org.solibre.init/tests/`: `check.h`,
  `CHECK`, no shared state between cases, `Covers: test-scaffolding
  R<n>` markers.
- `check-lines.sh` is Bash 4.4 or later, run by the gate on the macOS
  host with BSD `grep` and by bats in the container with GNU `grep`, and
  works with both. The POSIX sh scripts stay POSIX sh.
- `mull.yml` at the repository root follows the C guide's, with
  no diff scoping (R18); it's the base of each program's config (Scope).
- Every new or changed file passes the gate's linters.
- Never modify `vendor/*/*/src`.

## Assumptions

- Unattended decision: order tests check the event order, not
  `fake.said` and `fake.calls` apart, because apart they can't see the
  kernel mounts and the edition read swapped (R5). Not chosen: the two
  records checked separately, as the finding suggested.
- Unattended decision: the line rules take their files as arguments and
  the gate keeps choosing them. Not chosen: one script per rule, or the
  script listing files itself.
- Unattended decision: R9 includes a recipe whose first word is `mount`
  or `losetup`, which today's pattern misses. Not chosen: keeping the
  miss.
- Unattended decision: an unreadable file fails the rule (R11); today
  `! grep` passes it. Not chosen: keeping that.
- Unattended decision: R13 spies on the real `render_make`. Not chosen:
  a real failure to write the fragment, which needs pathgen to write
  both outputs atomically (a behaviour change); deleting the test;
  keeping the fake with a comment.
- Unattended decision: shell coverage is report-only, as both shell
  guides say kcov has no threshold. Not chosen: an 80% line floor.
  Now: mutation-scope R26.
- Unattended decision: Mull fails under 80% per program, the C guide's
  and the Python mutation tests' bar, and mutates only each program's own
  source, so a core mutant isn't scored against the step tests. Not
  chosen: one score over all programs; mutating every linked source;
  report-only.
  Now: mutation-scope R24.
- Unattended decision: seven programs scored under 80% in the spike, so
  the bar stays a failing check and the rebuild adds the C tests that
  bring each program to it (R27); only equivalent mutants are excluded,
  each with its reason, in a list under `tests/` (R28), since Mull's
  `// mull-ignore-next` comments would change files under `src/` (Q1);
  and results must repeat exactly (R29). Not chosen: report-only Mull;
  lowering the bar; a tolerance around the bar for scores that vary.
- Unattended decision: R28 allows a mutant no input can change, on
  grounds (a) to (c), so `early-boot-steps.c` 81:14, 81:37, 327:8, 327:25
  and 373:23 and `listing.c` 33:14 and 42:15 (ground (a): `snprintf`
  never returns 0 for a format holding constant text) may be listed,
  and a mutant some input reaches but a test
  can't easily drive stays a counted survivor. Not chosen: forbidding
  them (`steps/test_early_boot_steps` then scores 76.1%); lowering the
  bar; widening Scope to change `src/`.
- Unattended decision: R28's ground (d) keeps the spike's listed
  mutants whose change no input can observe though no constant decides it
  (`efivar.c:67:27`, `mounttab.c:47:24` and `48:17`, `blockdev.c:32:43`,
  `listing.c:20:45`: the order of two equal names changes no output).
  Not chosen: counting them (`sys/test_blockdev` then scores 71.4% while
  `blockdev.c:57:23` survives).
- Unattended decision: R27's bar is 80% per program; a survivor in a
  passing program is reported, not killed. Not chosen: 100%, or killing
  every listed survivor.
- User decision (2026-11-10): the audit's C mutation check covers all the
  init code, not just the lines changed against `master`. With the init on
  `master`, a diff-scoped Mull tests no mutants and passes trivially. So
  `mull.yml` has no `gitDiffRef` or `gitProjectRoot`, and every R18 source
  is mutated in full on every audit. Replaces the unattended decision that
  changed lines are measured against `master`'s tip. Not chosen: the merge
  base; mutating only the changed lines.
  Now: mutation-scope R1, R13.
- Unattended decision: the Makefile gains `TEST_CC` and a build-only
  target that, with `TEST_CC` set, compiles one file per command, so the
  audit builds Mull's programs from the same flags and source lists as
  `_c-tests`, and each program's source filter comes from a per-program
  config named with `MULL_CONFIG`. Not chosen: the audit copying each
  program's compile and link lines; per-object rules used by `_c-tests`
  too; one shared filter over all programs' sources.
- Unattended decision: a scratch tree that can't be removed fails its
  program (R25). Not chosen: a warning only.
- Unattended decision: only the gate's bats files run under kcov, since
  `tests/build/` needs a full build. Not chosen: adding them.
  Now: mutation-scope R26.
- A test program killed by a signal or a sanitizer abort may leave its
  scratch tree.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-09 | Summary, Scope, R17, R19, R27, R28, R29 | The rebuild adds C tests until every program scores 80%; equivalent mutants can be excluded with a reason; results must repeat; the score and survivor lines are defined; an empty program list fails. | spike-1: spec-reviewer 1, bug-reviewer 1; main agent's decision on the Mull results. |
| 2026-11-09 | Scope | The four `_c-tests` recipes become one rule with the same compiler, flags and sources; `TEST_PROGRAMS` and the listing target are allowed. | spike-1: spec-reviewer 3, architecture-reviewer 6. |
| 2026-11-09 | R19, R29, Interfaces | `c mutation tests` prints its result lines after `ok:` too, in a fixed order; R29 compares those lines. | spec-4: spec-reviewer 1. |
| 2026-11-09 | R28 | A missing list excludes nothing; a line for no program's source, or repeating an earlier one, is an unused exclusion. | spec-4: spec-reviewer 2. |
| 2026-11-09 | Interfaces | The score line's form: one decimal place, rounded down, `100.0` with no counted mutants. | spec-4: spec-reviewer 3. |
| 2026-11-09 | R29 | Runs compared on an unchanged tree and base branch. | spec-4: spec-reviewer 4. |
| 2026-11-09 | R28 | A malformed list line's message is printed once, before any program is mutated, with no result lines. | spec-5: spec-reviewer 1. |
| 2026-11-09 | R28, Assumptions | A mutant is excluded only on one of four grounds no input can change, its reason naming the ground; a mutant some input reaches stays a counted survivor. | spike-2: spec-reviewer 1, bug-reviewer 1; main agent's decision. |
| 2026-11-09 | R27, Assumptions | The bar is 80% per program, keeping the spike's cases; a survivor in a passing program needs no case. | spike-2: spec-reviewer 2; main agent's decision. |
| 2026-11-09 | R27 | `core/test_path` starts at 80%; the 100% run did not recur. | spike-2: spec-reviewer 3; main agent's decision. |
| 2026-11-09 | Scope | New scripts under `scripts/`, for the mutation score script. | spike-2: architecture-reviewer 1. |
| 2026-11-09 | R17 | The check fails when Mull can't build or run a program. | spec-6: spec-reviewer 1. |
| 2026-11-09 | Assumptions | `listing.c` 33:14 and 42:15 are named as ground (a). | spec-6: spec-reviewer 2. |
| 2026-11-09 | R28 | An equivalent mutant is defined against every input the code under test can receive, judged on the built init. | spec-6: spec-reviewer 3. |
| 2026-11-09 | Assumptions | The ground (d) list names `listing.c:20:45`, already excluded. | rebuild-3: spec-reviewer 2. |
| 2026-11-10 | Scope, R30, R31 | The test programs build per object into a persistent `TEST_OBJ`; `_prune-tests` zeroes coverage counters and drops stale programs. | User request: cache the test builds so unmodified code never recompiles. |
| 2026-11-10 | R20, R32 | Mull's programs build into a persistent folder keyed on the Mull config and the source's diff; only the report and scratch files are temporary. | User request: cache the Mull builds between audits. |
| 2026-11-10 | R20 | The audit's read-only containers drop all capabilities and gain no privileges; five are added back for the sys tests. | User request: deferred review finding security-reviewer 2. |
| 2026-11-10 | Scope | The gate runs the secrets scan and the bats files beside its other checks and leaves the ignored `build/` out of the secrets scan (`.gitleaks.toml`). | User request: shorten the gate (126 s to 27 s). |
| 2026-11-10 | R31 | `_prune-tests` also drops the objects and notes of a source a program no longer compiles, and accepts only a folder directly under `build/obj/tests`. | bug-reviewer 1 and 5 (build-cache-1): a deleted source left its `.gcno` for gcovr, and the guard let `build/obj` itself through. |
| 2026-11-10 | Scope | A background check of the gate also fails when its process ends non-zero without reporting. | bug-reviewer 4 (build-cache-1): a killed check passed the gate unnoticed. |
| 2026-11-10 | R30, R32 | The cache key includes the compiler's `--version` output, and Mull's key the runner's version and the plugin's content. | bug-reviewer 2 (build-cache-1): a toolchain bump reused objects the old one built. |
| 2026-11-10 | R30, R32 | The gate's and the audit's test folders carry an id of the checkout. | bug-reviewer 6 (build-cache-1): checkouts sharing the volume could link each other's objects. |
| 2026-11-10 | Scope, R18, R32, Constraints | The C mutation check mutates every line of the R18 sources, with no diff against `master`; the Mull key drops the source's diff. | User decision: with the init on `master`, diff-scoped Mull tested no mutants. |
| 2026-11-10 | R30 | Only the test objects are per checkout; the init objects and `paths.h` are shared and rebuilt by time. | bug-reviewer 3 (build-cache-2): R30 claimed more than the gate does. |
| 2026-11-10 | R28 | The listed `blockdev.c` mutant is at line 32, where the source has it now. | Found by mutating the whole init: the entry was stale, as a diff-scoped Mull never looked. |
| 2026-11-13 | R20 | The read-only containers also keep `NET_ADMIN` (already added by the audit), `MKNOD` and `SETPCAP`. | display-core fix round (display-core Q1, and its Scope): `seat-sys/test_lookup` failed its warm-up run without `MKNOD`, and `seat-sys/test_privileges` could take only one of its two outcomes without `SETPCAP`. |
| 2026-11-14 | R20, R30 | The build objects volume is `myfoss-os-build-obj$S`, where `$S` is the checkout suffix (empty in the main checkout, `-<name>-<hash6>` in a linked worktree). | parallel-checkouts R27: each worktree has its own Docker names. |
| 2026-11-18 | R20 | The read-only containers also keep `KILL`. | scene-workers R52: init's `sys/test_sweep` makes a kill-all child stop and expects init to kill it, which needs `CAP_KILL` as init has it. |
| 2026-11-19 | see Now lines | The requirements that name the seat helper gain `Now: seat-helper-split ...` lines, as that spec's Requirement map says. | seat-helper-split R32. |
| 2026-11-25 | R17 | A program unchanged since it passed keeps its result without running Mull. | gate-speed R12, which the user chose. |
| 2026-12-05 | R14, R20, R30, Definitions | R20's read-only `--network none` containers with their caps are replaced by two-instances R17 to R22; R30's `myfoss-os-build-obj$S` volume by R8, and its `gate-<id>` folder and checkout id by R44; the "Gate's bats files" definition, and so R14's shell coverage, are without `tests/host/` and the sandbox tests' folder (R25). | two-instances R43. |
| 2026-12-05 | R17 | With `MUTATION_PROGRAMS` set, Mull runs over the programs it names only; unset, over every program. | two-instances R43 (R47). |
| 2026-12-12 | R17, Definitions, Assumptions | R17, the Base branch definition and the 2026-11-10 user decision gain `Now: mutation-scope R1, R13.` (the audit's C mutation takes up only the programs the branch changed; each program taken up is still mutated over every line) | mutation-scope R23 |
| 2026-12-12 | Q3, Assumptions | Q3's "Python mutation 80%" and the Assumption naming the Python mutation tests' bar gain `Now: mutation-scope R24.` (the audit no longer runs Python mutation testing) | mutation-scope R25 |
| 2026-12-12 | R14, R15, R16, Interfaces, Assumptions | R14, R15, R16, the Interfaces' summary line and the two shell coverage Assumptions gain `Now: mutation-scope R26.` (the audit no longer runs a `shell coverage` check) | mutation-scope R27 |
| 2026-12-13 | R12, R14, R20, R30, R32, R22 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R21, R22, Q4 | Each gains a `Now:` line naming lint-test-caches. | lint-test-caches R24. |
| 2026-12-13 | Summary, Definitions, R13, R18, R19, R28, R26, Interfaces, Constraints | Paths moved by source-layout. The Interfaces say a rule may check the paths it is given, reading no file, printing each matching path as `<path>: <message>`. | source-layout R14, R24. |
