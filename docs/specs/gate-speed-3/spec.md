# Spec: gate-speed-3

## Summary

Six speed-ups to the commit gate (`scripts/check`) and the audit
(`scripts/audit`), in this order: the heavy bats files leave the commit
run for the full run; `--only <name>` runs one check with only the setup
it needs, narrowed as a commit run narrows it; the C mutation pass record
is keyed on only what each program reads; a full run in a child worktree
takes clang-tidy's remembered clean results; the audit skips its `gate`
step when any checkout's full run already passed the same tree; and the
audit runs at a lower CPU priority than other work, but for its timed
checks. The store's trim keeps pass records between audits, so the
mutation key can be reused. No check is removed:
each still runs in every full run, and so in vibes' check-all and the
audit. Builders and developers use the result, through the vibes commit
hook, check-all and the audit.
Now: mutation-scope R13, R24, R26.

Evidence, from the audits of `f1ffc84e` and `7e8eeb88` on 2026-12-09
(`.claude/worktrees/text-editor/.vibes/text-editor/audit-*.log`): the
audit's `gate` step ran in full both times (4,070 s and 4,193 s), its
`c++ lint` analysed every source (2,519 s and 2,583 s), and
`c mutation tests` took 6,175 s in the first; the heavy bats files' jobs
took 155 to 817 s each.

## Scope

**In scope:**

- `scripts/check`, `scripts/audit`, `scripts/tidy-cached.sh` where R16
  needs it, the Makefile's Mull and test data rules where R12 needs them,
  a new recorder of a program's inputs (R27), `tools/store` where R12 or
  R18 need it and its trim (R33, R34), the instance library `scripts/lib/instance/` and the step
  sandbox's setup `docker/step-sandbox/step-sandbox` for R22 (a change
  under `docker/` rebuilds the image and replaces each instance's container
  once, as two-instances R4 allows),
  their tests under `tests/scripts/` and `tools/store/tests/`, the README, `docs/README.md`,
  `GLOSSARY.md`, and the `Now:` lines and change log rows R26 gives
  earlier specs.

**Done by earlier work, not redone here:**

- gate-speed: the commit run's narrowing, `SLOW_BATS` path triggers (R3),
  clang-tidy's cache (R2) and the Mull pass record (R12), whose key today
  holds every test data file (`test-data.sum`), not only those a program
  reads.
- gate-speed-2: `STATIC_BATS` and `make_noop_build.bats`' narrowed paths
  (R1 to R11), the latter removed by R1. Its clang-tidy filter keying
  (R12 to R18) stays deferred.
- shared-tidy-cache and shared-store R48: one clang-tidy cache every
  checkout shares, with owner lists. Only commit runs read it; a full run
  analyses every source (gate-speed R2), which is why child worktrees
  miss it.
- two-instances: a child worktree runs in its parent's instance and lints
  under the parent's owner name (R13); each step has a cgroup of its own
  inside its run's (`make_cgroup` in `docker/step-sandbox/step-sandbox`).
- step-log, and from-vibes-audit-time item 1: time lines and the
  slowest-steps summary.
- from-vibes-audit-time item 2: `scripts/audit`'s `already_passed` skips
  the `gate` step only when vibes sets `VIBES_CHECK_ALL_PASSED` to `HEAD`'s
  tree. R18 and R19 add a record any full run leaves, so the skip no
  longer depends on that variable.
- `--only <name>` exists, for vibes' rules-bite, but runs as `--all` and
  does every run's setup first: the image, the instance, and a step
  listing the shell files. R6 to R11 change that.

**Out of scope:**

- The proposals of `.vibes/ideas/improved-test-performance.md` (objects
  per kind, programs run in parallel, shorter config server delays), shell
  coverage without its own run (from-vibes-audit-time item 3), the gate
  copy's stale objects and the C++ coverage md5 failure
  (gate-leaks-and-quirks), and the smoke test's speed under emulation.
- The gate's unit test pass records (shared-store R26), whose key keeps
  the whole test data sum.
- The vibes plugin, and the priority of any run the audit doesn't start.
- The audit's priority against steps in another checkout's instance (see
  Assumptions).

## Definitions

- **Gate, commit run, full run, static run, changed file:** as gate-speed
  defines them. A full run is `scripts/check --all`.
- **Heavy bats file:** a bats file so slow that only a full run runs it,
  never a commit run; R1 lists them. R25 copies this into the glossary.
- **Host check:** a check whose command runs only on the host: each
  `scripts/check-lines.sh` rule, `bundle ids`, `app manifests`,
  `helper sizes` and `core includes`. **Step check:** any other check.
- **Clean checkout:** one where `git status --porcelain` prints nothing.
  Its tree is `git rev-parse 'HEAD^{tree}'`.
- **Full-run pass:** the store's entry recording that a full run passed
  every check on a clean checkout of one tree, which lets the audit skip
  its `gate` step on that tree in any checkout (R18). R25 copies this into
  the glossary.
- **Program's inputs:** of a test program the audit mutates: the built
  program; each shared library it loads that the build made; and the paths
  its recording run (R27) used, each adding to the key:
  - a file it opened only for reading, or exec'd: its content;
  - a folder it listed: the names it held;
  - a path it only stat'd, or whose open, stat or exec failed: whether it
    exists and, when it does, its kind (file, folder or link).

  A path the run opened for writing, created, renamed or removed, such as
  its coverage counters (`.gcda`) or a file it made, is not an input, even
  when the run also read it. R30 says which other paths count.
- **Audit run:** `scripts/audit` and every process and run it starts, the
  `scripts/check --all` of its `gate` step and `scripts/smoke-test.sh`
  included.
- **Baseline:** the audit of master `7e8eeb88` begun 2026-12-10 12:35,
  logged in `.vibes/gate-speed-3/baseline-audit.log`.
- **Warm:** the image built, the instance running, the store and caches
  filled by an earlier run on the same tree, and nothing else running.

## Requirements

### Heavy bats files out of the commit run

- **R1:** The heavy bats files are `tests/scripts/smoke_test.bats`,
  `make_noop_build.bats`, `make_test_cache.bats` and
  `noop_stand_ins.bats` (D1). A commit run runs none of them, whatever
  changed, the file itself, `Dockerfile` and `docker/` included. A static
  run runs none, as before. The list replaces `SLOW_BATS`: as no bats file
  is then run on a path trigger, the path triggers (gate-speed R3,
  gate-speed-2 R9 to R11), `make_noop_build.bats`' left-out paths and
  their test (gate-speed-2 R10) are removed (D12).
  Now: mutation-scope R36.
- **R2:** A full run runs every heavy bats file in its shards (gate-speed
  R11, two-instances R49), as before, and starts the heavy files' jobs
  first, `noop_stand_ins.bats` now among them.
  Now: mutation-scope R36.
- **R3:** A commit run prints `skipped: <file>, which only a full run runs`
  on stderr for each heavy bats file, and no other `skipped:` line.
  Now: mutation-scope R36.
- **R4:** A test fails, naming the file, when the list of heavy bats files
  names a file that doesn't exist, doesn't match the gate's
  `BATS_PATHSPEC`, or is a static bats file.
  Now: mutation-scope R36.

### One check alone

- **R5:** `scripts/check` takes no argument, `--all`, `--static`,
  `--only <name>`, or `--all` and `--only <name>` in either order (D2).
  Anything else, `--static` with `--only` and an empty name included,
  prints `usage: scripts/check [--all | --static | [--all] --only <name>]`
  on stderr and exits 2.
- **R6:** `--only <name>` runs the check of that name and no other, on the
  files a commit run gives it; with `--all`, on the files a full run gives
  it. Acceptance: with one shell file changed, `--only 'shell lint'`
  lints it and the files `source` lines join to it (gate-speed R6), and
  `--all --only 'shell lint'` lints every shell file.
  Now: lint-test-caches R14.
- **R7:** `--only sandbox` runs the sandbox check, with or without
  `--all`, as a full run does. `--only 'shell tests'` runs the bats files
  a commit run selects; `--all --only 'shell tests'` runs every bats file,
  the heavy ones included.
  Now: mutation-scope R36.
- **R8:** Every name a run's `check` and `background` lines give can be
  named, `shell format` and `shell lint` included. A name no check has
  prints `no check named <name>` on stderr and exits 2, before any image is
  built, instance opened or step run.
- **R9:** `--only` of a host check builds no image, opens no instance and
  runs no step or `docker` command. Acceptance: with no `docker` on the
  `PATH`, `scripts/check --only 'bundle ids'` passes on a clean checkout.
  Since 2026-12-16 a boundary rule (a `scripts/check-lines.sh` check)
  runs in the background, four at a time, beside the checks after it, the
  tests included; `--only` of one still touches no Docker. A commit or
  `--static` run that changes or deletes only Markdown, outside any `tests/`
  folder, runs the secrets scan and the host checks and no other (W1).
- **R10:** `--only` of a step check opens the checkout's instance, as any
  run does, and runs no step but the check's own: the shell files are
  listed only for `shell format` and `shell lint`, the shared instance is
  opened only for `sandbox`, and the store is trimmed only for `tests`.
- **R11:** `--only` prints the check's time lines, its output when it
  fails, and the slowest-steps summary, and exits 0 when the check passes
  and 1 when it fails. It never leaves a full-run pass (R18).
  `--only 'shell tests'` without `--all` prints R3's `skipped:` lines; any
  other `--only` run prints none.
  Now: mutation-scope R36.

### The C mutation key

- **R12:** A program's Mull pass record (gate-speed R12, shared-store R28)
  is keyed on what gate-speed R12 lists, with the program's inputs in
  place of all the test data. A change to a file outside its inputs leaves
  its record in force. Acceptance: after a passing audit, changing a
  fixture that one C test program reads and another doesn't mutates the
  first again and not the second. Since 2026-12-15 the built program
  counts by its store key, not its bytes: `-grecord-command-line` puts
  the store's random stage folder in the bytes, so a program rebuilt
  after a trim never matched its record again (follow-up 6).
- **R13:** A program whose inputs aren't known (R28) is mutated, never
  skipped.
- **R14:** Each program's result lines, and the line
  `not mutating <program>: unchanged since it passed`, are as before
  (test-scaffolding R29); R35 adds one line at the end of the check's
  result lines.
- **R15:** Adding or removing a file in a folder a program listed changes
  its inputs; so does changing, adding or removing a file it opened for
  reading, and adding, removing or changing the kind of a path it only
  stat'd or failed to open.
- **R27:** The audit learns a program's inputs (D6) in its mutation step,
  on every audit, after building the program and before looking up its
  pass record, so no list of inputs is kept between audits (D14). It runs
  the built program once more, unmutated and apart from Mull's
  runs, with the program and arguments Mull gives it, under a recorder
  that traces it with `ptrace` and `ASAN_OPTIONS=detect_leaks=0`. The
  recorder follows every fork, clone and exec, and records the path of
  every open-like, stat-like and exec syscall, failed ones included, and
  every folder read with `getdents64`, on both aarch64 and x86_64 hosts
  (source: research/mutation-inputs.md).
  Now: mutation-build-reuse R1.
- **R28:** The program's inputs are unknown, and R13 mutates it, when the
  recording run exits other than 0, runs longer than three times Mull's
  timeout (90 s today, D11), or the recorder can't read a path,
  resolve a folder's file descriptor or working folder, or trace a process,
  such as one that made itself non-dumpable or changed its user (D9)
  (source: research/mutation-inputs.md). A recording run past its limit
  has every one of its processes killed. The step then prints
  `inputs of <program> unknown: <reason>` on stderr, the reason being
  `exit <n>`, `timed out` or what the recorder couldn't do. The mutation
  step kind, its capabilities included, is unchanged.
- **R29:** Mull's own runs, their environment and leak detection included,
  are as before: the recorder never runs inside them. The key covers only
  what the recording run reads, not what a mutant might read (D10).
- **R30:** Of the recorded paths, only those inside the checkout (`/os` in
  a step), its `build/` folder included, are among the program's inputs,
  besides the program and the shared libraries the build made, wherever
  they lie. A recorded path counts when it, or the file a link in it
  names, lies inside the checkout; a path lstat'd as a link adds that it
  is a link. Every other
  path, such as `/proc`, `/dev`, `/sys`, `/tmp`, the run's work folder,
  and the loader and system libraries the image provides, is ignored (D8).
  Since 2026-12-15 the program the recorder runs is no input either: the
  key holds it by its store key (R12), as its bytes, which hold the
  store's random stage folder, change whenever it is rebuilt
  (follow-up 6). A program it runs in turn still counts.
- **R31:** The toolchain's identity stays in the key as gate-speed R12 and
  the audit hold it today, not through recorded paths: the built program,
  whose bytes depend on the compiler and its flags, Mull's config,
  `mull-runner --version` and the plugin's hash. As today, the key names
  neither the image's id nor the image's system libraries.

### Pass records kept between audits

- **R33:** The store's size-based trim (shared-store R33) never removes a
  pass record: an entry of the store's `records` kind, such as the
  Mull pass records, the full-run passes, the gate's unit test and
  coverage records and the audit's fuzz pass records, as the store can't
  tell them apart (D16).
  Records still count towards the store's size and cap; the trim removes
  other entries, oldest use first, as before. A store still over its cap
  after that prints shared-store R33's line as `store: <y> GB is over the
  cap of <cap> GB in pass records and entries used in the last hour; raise
  SOLIBRE_STORE_CAP_GB`. Acceptance: on a store over
  its cap, a record last used 7 hours ago survives a trim that removes an
  object used 30 minutes later.
- **R34:** Every trim, over the cap or not, first removes each pass record
  unused for more than 14 days. A record's last use is the time the store
  marked it used, as every entry's (shared-store R35): when it was
  recorded and each time a lookup found it (`records todo`, `show`, `file`
  or `pass`), or the entry's own time when it has no such mark. The
  removed records count in the trim's `store: trimmed <n> entries, <x> GB`
  line, which a trim that removed anything prints even when the store is
  under its cap (shared-store R33 printed it only over the cap), and
  nothing is printed when it removed nothing. Acceptance: a trim removes a
  record last used 15 days ago and keeps one used 13 days ago, and under
  the cap prints the `store: trimmed` line for the one it removed.
- **R35:** The audit's `c mutation tests` check ends its result lines with
  `reused <n> of <m> programs, unchanged since they passed`, `<m>` being
  the programs it took up (after `MUTATION_PROGRAMS`), reused or mutated,
  and `<n>`
  those that printed R14's `not mutating` line, `0` included. So the
  count shows in the audit's log whether the check passes or fails. It
  isn't printed when the check stops before mutating any program.
  Now: mutation-scope R11, R12.
- **R36:** The README's paragraph on the store's cap says that the trim
  never removes a pass record, and that a pass record goes once unused for
  14 days; its command table's `make trim-store` row says the trim skips
  pass records and removes those unused for 14 days; `GLOSSARY.md`'s Store
  says the same.

### clang-tidy's cache in child worktrees

- **R16:** A full run in a child worktree takes a remembered clean result
  as a commit run does (gate-speed R2): a source clean before under the
  same key isn't analysed again (D3). It still replaces its owner's list
  with every key it found or took as clean (shared-tidy-cache R2). A full
  run anywhere else analyses every source, as before.
  Now: lint-test-caches R1.
- **R17:** The key and the cache's layout are as before, so a key found
  clean in any checkout counts. Acceptance: a check-all child's full run,
  after a passing full run in its parent on the same tree, analyses no
  source.
  Now: lint-test-caches R7.

### The audit reuses a passing full run

- **R18:** A full run without `--only`, outside a gate copy, that passes
  every check, on a checkout clean when it starts and when it ends with the
  same tree both times, leaves a full-run pass for that tree in the store
  (D4). The pass is a store entry written through `tools/store`, as the
  Mull pass records are (ADR 0006), keyed by the SHA-256 of the fixed tag
  `full-run-pass` and the tree id, so the store's cap counts it and R34's
  expiry may remove it. A run that fails, is interrupted, or whose checkout
  isn't clean or changes tree leaves none, and removes no pass.
- **R19:** The audit's `gate` step is reported passed without running
  when the checkout is clean and either `VIBES_CHECK_ALL_PASSED` is its
  tree, as before, or the store holds a full-run pass for its tree. It
  then prints `[<date> <time>] ok: gate (already passed on this tree)`, as
  before. Otherwise it runs `scripts/check --all`, which leaves a pass when
  it passes.
- **R20:** When the store can't be read for the pass, the `gate` step runs
  `scripts/check --all`.

### The audit at lower priority

- **R21:** Every process an audit run starts on the host, QEMU and make
  included, but those of its timed checks (R32), runs at a niceness 10 above the one `scripts/audit` started
  with, at most 19 (D5).
- **R22:** The cgroup of every run an audit run opens in a checkout's instance (D15) has
  a CPU weight of 10, which the run's steps share, but while a timed check
  runs (R32); the run of its nested `scripts/check --all` is one of them.
  Every other run's cgroup keeps the default, 100, so a gate's step and an
  audit's step in one instance that both want the CPU get about ten to one.
  The step sandbox's setup sets the weight when it makes the run's cgroup,
  and changes it for R32, as the audit asks; no step writes a cgroup
  (ADR 0007). Acceptance: during an audit, each of its runs' cgroups, the
  nested full run's included, has `cpu.weight` 10 but during a timed
  check, when the audit's run has 100, and a commit run's, in a gate copy
  of the same checkout, has 100.
- **R32:** The audit's timed checks, `text area speed` and `smoke test`,
  run at the default priority and weight (D13), in the audit's own run and
  folders, as today: the sandbox's setup gives that run's cgroup weight 100
  before each timed check starts and 10 again once it ends, and their host
  processes, QEMU included, run at the niceness `scripts/audit` started
  with. The audit runs its checks one at a time, so no other audit step
  shares the 100. No run is opened for them, so two-instances R16 and R26
  are kept. Their limits and result lines are as before.
- **R23:** `scripts/check`, run other than by an audit run, keeps the
  default priority and weight.

### Documents

- **R24:** The README's gate section says that the heavy bats files, named,
  run only in a full run and how to run one alone (`scripts/test-one`);
  gives `--only`'s two forms and that a host check needs no Docker; says a
  child worktree's full run takes clang-tidy's remembered results; and says
  the audit skips its `gate` step after a full-run pass and runs at lower
  priority, but for its timed checks, which run at the default priority
  so contention doesn't fail them (R32). `scripts/check`'s and `scripts/audit`'s opening comments say
  the same of themselves.
  Now: mutation-scope R36.
- **R25:** `docs/README.md`'s Specs list gains `gate-speed-3`, and
  `GLOSSARY.md` gains Heavy bats file and Full-run pass, as this spec
  defines them.
  Now: mutation-scope R36.
- **R26:** These requirements gain a last line `Now: gate-speed-3 R<n>.`
  naming the requirement that changes them, or `Now: gate-speed-3 R33,
  R34.` for two, joined to any `Now:` line they
  have (as `Now: gate-speed-2 R2; gate-speed-3 R5.`), and each spec a
  change log row:
  - gate-speed R1 (R5), R2 (R16), R3 (R1), R11 (R2), R12 (R12), R14 (R19),
    and Q2 (R1: a heavy bats file is checked only in a full run);
  - gate-speed-2 R4, R9, R10 and R11 (R1), and its deferred R15 (R16);
  - shared-store R28 (R12) and R33 (R33, R34).
  Now: mutation-scope R36.

  shared-tidy-cache R2 gains none: its full lint already replaces the
  owner's list with the keys it took as clean, as R16 keeps.

## Interfaces

- `scripts/check [--all | --static | [--all] --only <name>]`: statuses 0
  (passed), 1 (a check failed) and 2 (usage error, or no check of that
  name). Time lines and `Failed:` line as before.
- `scripts/audit`: arguments, check names and result lines as before, but
  for R35's line in `c mutation tests`.
  Now: audit-unknown-inputs R1, R5; mutation-build-reuse R13; mutation-scope R11.
- The store's over-cap line on stderr names pass records (R33).
- New stderr lines: `skipped: <file>, which only a full run runs` (R3);
  `inputs of <program> unknown: <reason>` (R28); `no check named <name>`
  keeps its wording, now before any setup (R8). Failures of the internals
  have the wording the design gives them: `could not record the full-run
  pass` (the run's status stays as its checks made it), `gate: a step ran
  before the run was opened`, `start priority: runner <pid> is gone` and `no
  status for <command>`, and `instance: SOLIBRE_RUN_WEIGHT must be a whole
  number from 1 to 10000`. The step sandbox's setup has a new `weight`
  command.

## Quality requirements

Each is measured once, at the finish, on the M4, warm unless it says
otherwise, against the baseline where it names it.

- **Q1:** Measured at the finish: the audit's `gate` step on a tree with a
  full-run pass takes at most 10 s, against the baseline's `gate` step.
- **Q2:** Measured at the finish: a full run in a child worktree, after a
  passing full run on the same tree in its parent, spends at most 300 s in
  `c++ lint`, against the baseline's `c++ lint`.
- **Q3:** Measured at the finish: after a passing audit, an audit of a tree
  that differs only in one test data file no C test program reads spends
  at most 10% of the baseline's `c mutation tests` time in that check, and
  its R35 line reports every program reused but those whose inputs are
  unknown (R28).
- **Q4:** Measured at the finish: a commit run of a commit that changes
  only the Makefile spends at most 300 s in `shell tests`, against the
  baseline's slowest heavy bats job.
  Now: mutation-scope R36.
- **Q5:** Measured at the finish, on a clean checkout:
  `scripts/check --all --only <name>` takes at most 5 s for every host
  check, and for each step check at most 20 s more than that check's time
  in the baseline's `gate` step.
- **Q6:** Measured at the finish: a commit run of a one-source C++ change,
  in a gate copy of the parent checkout, started while a child worktree's
  audit runs its `c mutation tests` in the same instance,
  takes at most 1.5 times the same run with nothing else running (vibes
  0.10.1 measured 13 to 20 min against 3 to 5 before this task).
- **Q7:** Measured at the finish: with nothing else running, each audit
  check other than `gate` and `c mutation tests` takes at most 5% longer
  than in the baseline.

## Constraints

- No check is removed: every check the gate or audit runs today still runs
  in every full run and every audit, with its tools, flags and floors.
  Now: mutation-scope R13, R24, R26.
- The store is only added to: the full-run passes and the records under
  the new mutation keys are new entries; no existing key, record, folder or layout of the store
  changes or is removed (ADR 0006). The one change to what exists is the
  trim's policy for records (R33, R34; D16), which changes no key, record
  or layout.
- Steps stay in their instance's one container, sandboxed per step (ADR
  0007); nothing creates a container or volume (two-instances R5).
- Bash for `scripts/check` and `scripts/audit`, POSIX sh for
  `tidy-cached.sh`, Python 3 for `tools/`, to their guides; tests in
  `tests/scripts/`, the recorder's Python tests in `tools/inputtrace/tests/`
  beside the project's other tool tests and the trim's in `tools/store/tests/`,
  each naming `Covers: gate-speed-3
  R<n>`.
- Vendor sources stay unmodified, nothing under `src/` changes, and the
  vibes plugin isn't changed.

## Assumptions

- Unattended decision (D1): the four files over 120 s are heavy, as R1
  lists. Not chosen: also every file over 60 s.
- Unattended decision (D2): `--only <name>` narrows as a commit run does,
  and `--all --only <name>` runs on every file (R6). Not chosen: `--only`
  as a full run, as today.
- Unattended decision (D3): only a child worktree's full run takes
  clang-tidy's remembered clean results (R16). Not chosen: every full run
  takes them.
- Unattended decision (D4): the full-run pass is kept in the store, added
  only (R18). Not chosen: the checkout's work volume.
- Unattended decision (D5): niceness +10 on the host and CPU weight 10 in
  the audit's runs (R21, R22). Not chosen: niceness 19 and weight 1.
- Unattended decision (D6): a program's inputs are learned by recording
  what it opens and lists in a run (R27). Not chosen: a list of data files
  for each test kind in the Makefile.
- D7 was withdrawn in an earlier draft; its id isn't reused.
- Unattended decision (D8): only recorded paths inside the checkout, its
  `build/` folder included, count (R30); the image's identity stays out of
  the key as today, the toolchain's covered as R31 says. Not chosen: also
  hash every recorded file under the image's system folders, such as `/usr`
  and `/etc`.
- Unattended decision (D9): a program that becomes non-dumpable or changes
  its user is always mutated, and the mutation step kind is unchanged
  (R28). Not chosen: give the recorder `CAP_SYS_PTRACE`, dropped for the
  traced program, changing the `mutation` row of two-instances design.md's
  Kinds table.
- Unattended decision (D10): the key covers only what the unmutated run
  reads (R29). Not chosen: record inside every Mull run through
  `mull-runner --test-program`, with leak detection off in Mull's runs.
- Unattended decision (D11): the recording run's limit is three times
  Mull's timeout, past which the program is mutated (R28). Not chosen:
  Mull's timeout itself, which tracing's slowdown could pass; no limit.
- Unattended decision (D12): the heavy list replaces `SLOW_BATS`, and the
  path triggers, left-out paths and their test go (R1). Not chosen: keep
  them with no run using them.
- Unattended decision (D13), changed by the main agent: `text area speed`
  and `smoke test` run at the default priority and weight, the audit's run
  given weight 100 while each runs (R32). Not chosen: a run of their own,
  which clashes with two-instances R16 and R26 on the audit's fixed
  folders; run them
  at the audit's lower priority like every other check, which lets other
  work's contention fail them on time (flaky timing failures).
- Unattended decision (D15): the instance passes a weight to a checkout's
  container only, never to the shared container's `drop` or `run`. The
  shared instance runs master's image until this task's is master's, and
  that image's setup refuses `--weight` (status 125), which would fail a
  seed step or a store write in an audit's own run. So R22's weight is
  that of a checkout's runs and their steps; the shared container's short
  calls keep the default. Not chosen: passing it once the shared image
  accepts it, which needs a probe of the container's setup on every call.
- Unattended decision (D14): each audit records every program's inputs
  before its lookup, keeping no list (R27). Not chosen: record after
  mutating and keep the list as a store entry keyed on the built program
  and Mull's key, which saves a traced run per program but adds a kind of
  entry.
- The user's decision (D16, 2026-12-11, attended): pass records leave the
  size-based trim and expire once unused for 14 days (R33, R34), and the
  mutation check reports its reuse (R35); recording stays per program per
  audit (D14). This changes the trim's policy, against the user's first
  "store changes add only", but no key or layout. Not chosen: leave the
  trim alone here and change it in a separate task, which leaves Q3
  missed, as the trim evicted the first audit's records before the second
  (`.vibes/gate-speed-3/diagnosis-reuse.md`).
- The mutation step can trace its own child: the instance's seccomp
  profile allows `ptrace` and `process_vm_readv`, and no Yama or AppArmor
  applies; an `LD_PRELOAD` interposer would miss glibc's internal opens and
  raw `syscall()` (source: research/mutation-inputs.md). This was probed
  on aarch64 only; amd64 is assumed from the same seccomp rules.
- The recording runs of every program fit in Q3's budget: C test programs
  run in seconds, well under Mull's 30 s timeout.
- The heavy bats files are those whose slowest job took over 120 s in the
  `gate` step of the `7e8eeb88` audit of 2026-12-09
  (`.claude/worktrees/text-editor/.vibes/text-editor/audit-7e8eeb88.log`):
  `smoke_test` 539 to 817 s a shard, `make_noop_build` 550 and 778 s,
  `make_test_cache` 766 s and `noop_stand_ins` 155 s. The next, such as
  `make_target_store` at 95 s, stay.
- rules-bite applies its breach with `git apply`, uncommitted, so its
  files are changed files and a narrowed `--only` still sees them
  (`lib/rules_bite/cli.py` in vibes 0.10.1); the line rules read every file
  in any mode.
- A tree names everything a full run's result depends on but the host's
  bats-core and Docker Desktop, so a full-run pass is never wrong. R34's
  expiry may remove one, and the `gate` step then runs.
- An image change that alters only a system library a test program loads
  leaves its Mull record in force, as today's key does (`MULL_PROGRAM` in
  `scripts/audit` hashes no image id).
- The first audit after this task mutates every program once, as every key
  changes; the old records stay until R34 removes them, 14 days unused.
- Pass records are small: the shared store held 821, 0.37 GB in all, on
  2026-12-11 (diagnosis-reuse.md), so keeping them out of the size-based
  trim moves almost nothing onto other entries.
- The step sandbox gives each run a cgroup under `runs/` with the `cpu`
  controller, so weights compete between runs of one instance. A child
  worktree's audit runs in its parent's instance, where a fixer's gate
  runs. Against another checkout's instance the weight has no effect;
  vibes 0.10.1 starts the audit only while no builder runs.
- On macOS, `nice` lowers QEMU's share against the Docker Desktop VM, which
  runs at the default priority.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-10 | Constraints | Cites ADR 0006 alone for the store's add-only rule, no longer ADR 0004 | project-docs-reviewer 1 (design-1): ADR 0004 is superseded by 0006 |
| 2026-12-10 | R22, D15 | The weight is passed to a checkout's container only, not to the shared container's calls | spec-reviewer 1: the shared instance runs master's image, which refuses `--weight` |
| 2026-12-10 | Constraints, Interfaces | The recorder's Python tests live in `tools/inputtrace/tests/`; the internal failures' stderr lines and the setup's `weight` command are listed | spec-reviewer 1, rebuild-1 |
| 2026-12-11 | R22, D15 | Names a checkout's runs and their steps, not drops; wording only | spec-reviewer R2-2 |
| 2026-12-11 | R33 to R36, D16, R14, R18, R26, Q3, Scope, Interfaces, Constraints, Assumptions | Pass records leave the size-based trim and expire after 14 days unused, and the over-cap line names them; the mutation check reports how many programs it reused; Q3's measurement reads that line | Q3 missed at the finish: the trim evicted the first audit's Mull records (`.vibes/gate-speed-3/diagnosis-reuse.md`); the user's decision D16 |
| 2026-12-11 | Interfaces | The `scripts/audit` bullet gains `Now: audit-unknown-inputs R1, R5.` (the mutation check's result lines name and count programs with unknown inputs, before R35's line) | audit-unknown-inputs Scope |
| 2026-12-12 | R27, Interfaces | R27 gains `Now: mutation-build-reuse R1.`, and the `scripts/audit` bullet's `Now:` line adds mutation-build-reuse R13 (the mutation check's result lines count the programs built, before the `inputs unknown:` lines) | mutation-build-reuse R15 |
| 2026-12-12 | R35, Interfaces, Summary, Constraints | R35 gains `Now: mutation-scope R11, R12.`, the `scripts/audit` bullet's `Now:` line adds mutation-scope R11, and the Summary's and Constraints' "No check is removed" gain `Now: mutation-scope R13.` (the audit's C mutation takes up only the changed programs; `scripts/mutation` runs the whole tree) | mutation-scope R23 |
| 2026-12-12 | Summary, Constraints | "No check is removed" gains `Now: mutation-scope R13, R24.` (the audit's `python mutation tests` check was removed by the user's decision) | mutation-scope R25 |
| 2026-12-12 | Summary, Constraints | "No check is removed" gains `Now: mutation-scope R13, R24, R26.` (the audit's `shell coverage` check was removed by the user's decision) | mutation-scope R27 |
| 2026-12-13 | R1, R2, R3, R4, R7, R11, R24, R25, R26, Q4 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R6, R16, R17 | Each gains a `Now:` line naming lint-test-caches. | lint-test-caches R24. |
| 2026-12-13 | Scope, Constraints, Change log | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R25. |
