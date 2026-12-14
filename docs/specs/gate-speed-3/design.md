# Design: gate-speed-3

## Kind of software

Build and test tooling: the gate's and the audit's Bash, two small Bash
libraries, the instance library, the step sandbox's POSIX sh setup, and one
new Python command-line tool, the inputs recorder. The command-line tools
guide (`architecture/command-line-tools.md`) applies to the recorder and to
the audit's front (see Start priority): data alone on stdout, statuses 0, 2
for usage and 128 plus the signal when interrupted, and an interrupted run
that leaves no process behind. Otherwise the general page: scripts kept as
functions with their I/O at the edges, and the recorder as a pure core
between thin edges. Nothing under `src/`
changes; the Makefile and `scripts/tidy-cached.sh` need no change, and of
`tools/store` only the trim does (R33, R34).

## Approach

Each speed-up goes in the one place that owns its decision:

- **Heavy bats files (R1 to R4):** `HEAVY_BATS`, an array in
  `scripts/check`, replaces `SLOW_BATS`, `BATS_IMAGE_PATHS` and `changed`.
  `select_bats` leaves the heavy files out of a commit run with R3's line;
  `bats_jobs` starts them first. `noop_stand_ins.bats` keeps its two tests
  of `make_noop_build.bats`' isolation (its `setup_file` runs every
  stand-in; its tests reach the checkout only for scripts) and loses the
  four that read the left-out paths, which R1 removes.
- **One check alone (R5 to R11):** one pass over the checks, as today, with
  the run opened lazily: `open_run` (disk floor, the copy's times, the
  instance, the shared one for `sandbox`) runs once, before the first step
  of any kind: a step check, a background check, or a step outside a check,
  such as the shell-file listing. Host checks run through `host_check`,
  which never opens it. So a host check alone touches no
  Docker (R9), and a name no check has is found at the pass's end with
  nothing opened (R8). `--only` keeps the mode it was given with: commit,
  or all with `--all` (R6).
- **The C mutation key (R12 to R15, R27 to R31):** `MULL_PROGRAM` runs the
  built program once under `python -m tools.inputtrace`, which traces it
  with `ptrace` and prints the digest of its inputs; that digest replaces
  `test-data.sum` in the pass key. The make call names `_references` in
  place of the sum, so the reference images are still built and nothing
  else hashes every data file.
- **clang-tidy in child worktrees (R16, R17):** `set_names` also keeps the
  checkout's kind from `instance_context`; `cxx_lint_group` reads the cache
  (`TIDY_READ=1`) in every run but a full run outside a child worktree.
  `tidy-cached.sh` already adds a key taken clean to the owner's list.
- **Full-run pass (R18 to R20):** a new library, `scripts/full-run-pass.sh`,
  owns the clean tree, the pass's key and its one store step each way, for
  the gate to leave a pass and the audit to look one up, through
  `tools/store`'s existing `records key`, `records pass --key` and `records
  file` (ADR 0006).
- **Lower priority (R21 to R23, R32):** a process can't lower its own
  niceness without privilege, so `scripts/audit` starts as a **front** at
  the niceness it was given, and runs the audit itself, the **body**, under
  `nice -n 10` with `SOLIBRE_RUN_WEIGHT=10`. The front serves one kind of
  request: run a timed check's command at its own niceness, in the body's
  run, streaming its stdout and stderr back each to its own stream
  (`scripts/start-priority.sh`). The front owns the body and every served
  command, and ends them on every exit. Instance
  passes the weight to the setup with the steps' `run` calls in the
  checkout's container only (spec D15), and the setup writes it once, when it makes the cgroup; the body
  asks the setup to set its run's weight to 100 around each timed check and
  back to 10 after.
- **Pass records kept (R33 to R35):** the store tells entries apart only by
  kind, so `tools/store/trim.py` treats the whole `records` kind alike: an
  age pass expires records first, and the size pass skips them.
  `mutate_c_programs` counts the programs `mutate_program` reused and
  appends R35's line.

No decision record: none of these is hard to reverse. Within ADR 0006 and
0007: the store only gains entries, the cap still counts and trims only
entries (the records' expiry is a trim of entries too), and only the setup
writes a cgroup.

Alternatives considered:

- **A table of check names and kinds** for R8 and R9. Not chosen: it would
  repeat every `check` line; the lazy open needs only which function a line
  calls.
- **A listing pass before the run.** Not chosen: it doubles the host's `git
  ls-files` calls, against Q5's 5 s.
- **Renicing the audit's own shell, or each check's subshell.** Not chosen:
  the first can't come back up for the timed checks, and the second leaves
  the audit's own `date`, `tee` and `docker` calls at full priority (R21).
- **The weight in the Run handle.** Not chosen: a run the body starts fresh,
  such as the disk floor's, has no handle; an environment value reaches
  every process the body starts, and none the front starts.
- **Seccomp `RET_TRACE` stops** in the recorder, stopping only at the path
  syscalls. Not chosen at first: it adds a BPF program and a stacking rule
  with the tests' own filters. Plain syscall stops are taken unless Q3's
  measurement misses, when this is the change to make.
- **The recorder in C.** Not chosen: `tools/` is Python (the spec's
  Constraints), `ctypes` reaches `ptrace` and `process_vm_readv`, and the
  research probe was Python.

## Components

### Gate (`scripts/check`)

- **Job:** as before; now also leaves a full-run pass, runs `--only` alone,
  and reads clang-tidy's cache in a child worktree's full run.
- **Depends on:** Instance, `full-run-pass.sh`, `step-times.sh`,
  `cleanup.sh`, `check-lines.sh`, `tidy-cached.sh`, git.
- **Interface:**
  - `read_mode <arg>...`: sets `GATE_MODE` (`commit`, `all`, `static`) and
    `ONLY_CHECK` from R5's forms, or prints R5's usage and returns 2.
  - `wants <name>`: succeeds when no `--only` was given or it names that
    check; marks nothing. Guards the shell-file listing (`shell format`,
    `shell lint`) and `select_bats`' `skipped:` lines (`shell tests`).
  - `check <name> <command>...` (step check) and `background`: as before,
    but call `open_run` before running. `host_check <name> <command>...`:
    as `check`, never opening the run; every `check-lines.sh` rule, `bundle
    ids`, `app manifests`, `helper sizes` and `core includes` use it.
  - The shell-file listing, a step outside any check, calls `open_run` in
    `main`'s shell before `shell_files_listed`. Any future step outside a
    check does the same.
  - `open_run`: once per run, `disk_floor`, `take_checkout_times`,
    `instance::open run`, then `instance::open shared` when
    `runs_sandbox_tests`, then sets `RUN_OPENED=1`; exits as `main` does
    today on failure. It runs only in `main`'s shell, so the run and its
    cleanup stay that shell's. `dev` and `dev_obj` fail with `gate: a step
    ran before the run was opened` when `RUN_OPENED` is unset, so a step
    that skips `open_run` fails in every mode, not only under `--only`.
  - `runs_sandbox_tests`: a full run without `--only`, or `--only sandbox`.
  - `HEAVY_BATS`: a `readonly` array of R1's four paths, each with its
    measured time in the comment above it. `select_bats <file>...` prints
    the files the run runs: static, as before; all, every one; commit,
    all but the heavy ones, printing R3's line for each when `wants 'shell
    tests'`. `bats_jobs` prints the heavy files' jobs first.
  - `set_names`: sets `CHECKOUT_SUFFIX` as before and `CHECKOUT_KIND`, the
    third field of `instance_context`. `tidy_read`: prints `0` in a full run
    whose `CHECKOUT_KIND` is neither `audit` nor `check-all`, else `1`.
  - `leave_full_run_pass <start tree>`: R18's conditions, then
    `full_run_pass::record`.
- **Entry points:** all the script's functions and tables, as gate-speed-2
  has it; the names `check-file` and `test-one` use keep their names and
  meaning. `SLOW_BATS`, `BATS_IMAGE_PATHS` and `changed` go.

### Full-run pass (`scripts/full-run-pass.sh`)

- **Job:** the one place that knows a clean checkout's tree and the pass's
  key, tag and store steps (R18 to R20).
- **Depends on:** Instance (`instance::step store`), `tools/store`, git.
- **Interface:** `full_run_pass::clean_tree`: prints `git rev-parse
  'HEAD^{tree}'` when `git status --porcelain` prints nothing, else nothing.
  `full_run_pass::record <tree>`: one store step that forms the key with
  `records key --text full-run-pass --text <tree>` and records it with
  `records pass --key <key> --file <file holding the tree>`.
  `full_run_pass::found <tree>`: one store step that succeeds when `records
  file <key> tree` names a file holding that tree; fails when it doesn't or
  the step fails.
- **Entry points:** the file, sourced by `scripts/check` and `scripts/audit`.

### Audit (`scripts/audit`)

- **Job:** as before; now launches its body at lower priority, runs its
  timed checks at the front's, skips `gate` after a full-run pass, and
  keys each program's Mull record on its inputs.
- **Depends on:** Instance, `full-run-pass.sh`, `start-priority.sh`,
  `step-times.sh`, `tools/inputtrace` (in `MULL_PROGRAM`), `tools/store`.
- **Interface:**
  - `main`: the body is chosen by an explicit internal first argument,
    never by the environment. Without it, the front: `start_priority::launch
    10 -- env SOLIBRE_RUN_WEIGHT=10 "${BASH}" "$0" --start-priority-body
    "$@"` and exit with its status; `launch` appends the folder as the
    body's last argument and starts the body as a process group of its
    own, which a stop signals whole. With `--start-priority-body`, `main`
    shifts that word, reads the folder from the last argument (`body_folder`),
    keeps it in a non-exported
    `START_PRIORITY_DIR` for `start_priority::run`, and runs the body, as
    `main` is today. An inherited `START_PRIORITY_DIR` is ignored: the
    front unsets it. The constants are `AUDIT_NICENESS=10` and
    `AUDIT_CPU_WEIGHT=10`; `DEFAULT_CPU_WEIGHT=100`.
  - `at_start_priority <command>...`: `instance::run_weight 100`, then
    `start_priority::run`, then `instance::run_weight 10` whatever the
    command's status; ends with the command's status, or 1 when a weight
    can't be set. `check 'smoke test' at_start_priority
    scripts/smoke-test.sh`; `text_area_speed` runs `at_start_priority
    "${INSTANCE_CLI}" step make -- make -s _text-area-speed >>"${RESULTS}"`,
    so only the command's stdout reaches `RESULTS` and its stderr (time
    lines, make's errors) reaches the check's output, as today.
  - `already_passed`: the clean tree is not empty and either
    `VIBES_CHECK_ALL_PASSED` is it or `full_run_pass::found` it.
  - `MULL_PROGRAM`: after `make` (with `_references`), runs the recorder
    with `--root /os --limit-ms $((timeout * 3))`, the program and `${work}`,
    and `ASAN_OPTIONS` with `detect_leaks=0` appended. On `inputs <digest>`
    the digest takes `test-data.sum`'s place in the pass key and the lookup
    is as before. Otherwise it prints `inputs of <program> unknown:
    <reason>` on stderr, skips the lookup and prints `key -`, then mutates.
    `mull-runner`'s line and environment are unchanged (R29).
  - `MULL_SCORE`: records nothing when its key is `-` (R13).
  - `mutate_program`: on `unchanged`, as before, and adds 1 to the caller's
    `reused` (a `local` of `mutate_c_programs`, which `step::timed` runs in
    the same shell). `mutate_c_programs`: after the loop and the
    equivalent-mutant lines, appends `reused <reused> of <programs> programs,
    unchanged since they passed` to `RESULTS` (R35); its early returns
    append nothing.
- **Entry points:** as before: `main` when run, its functions when sourced
  by its tests.

### Store trim (`tools/store/trim.py`)

- **Job:** as before, but pass records leave the size pass and expire by
  age (R33, R34).
- **Interface:** `trim()` as before. New constant `RECORD_EXPIRY_SECONDS =
  14 * 24 * 3600`. Under the trim lock, after the stage and trash sweeps:
  `_expire_records` discards each `records` entry whose `_last_use` (the
  `used/<key>` stamp's time, else the folder's) is more than that before
  now, with its stamp, on every trim, over the cap or not; then the scan,
  and `_remove_entries` skips every `records` entry. The size and cap still
  count the records left. The expired records add to `Trimmed.removed` and
  `freed`, so the CLI's `store: trimmed` line counts them; the over-cap
  check is unchanged, and the CLI's over-cap line gains `pass records and`
  (R33).
- **Entry points:** `tools.store trim` and `trim.trim`, as before.

### Start priority (`scripts/start-priority.sh`)

- **Job:** run a command at the front's niceness on behalf of a body
  started below it (R21, R32); own the body, the runner and every served
  command, and end them on every exit.
- **Depends on:** `cleanup.sh`, `nice`, `mkfifo`, `kill`.
- **Interface:**
  - `start_priority::launch <increment> -- <body>...` (the front): makes a
    folder with a request FIFO, starts `start_priority::serve` in the
    background and writes its pid to the folder's `runner.pid`, unsets
    `START_PRIORITY_DIR`, runs the body under `nice -n <increment>` (POSIX
    `nice` adds and stops at 19) with the folder as its argument (see
    Audit's `main`), and waits on the body's pid. It registers one stop
    through `cleanup.sh` that runs on every exit: TERM to the body if it is
    still running, then stops the runner, which ends its served command's
    process group, then removes the folder. Normally it returns the body's
    status; interrupted by INT or TERM it exits 128 plus the signal.
  - `start_priority::run <command>...` (in the body): fails with
    `start priority: runner <pid> is gone` and status 1, without opening
    any FIFO, when `kill -0` of the pid in `runner.pid` fails. Otherwise
    makes a request folder with three FIFOs of its own, `stdout`, `stderr`
    and `status`, writes the request (the command's words, `PWD` and
    `SOLIBRE_RUN`, NUL separated), sends its number, then copies `stdout`
    to its stdout and `stderr` to its stderr as they come, so `step::run`'s
    time lines stream to stderr, and returns the status the runner writes;
    an empty status (the runner ended mid-request) is status 1 with
    `start priority: no status for <command>`.
  - `start_priority::serve`: with `set -m`, so each served command is a job
    in a process group of its own; for each request, runs the command in
    its folder with that `SOLIBRE_RUN`, stdout to the `stdout` FIFO and
    stderr to the `stderr` FIFO, waits on its pid, then writes its status,
    127 when it can't start. On TERM it sends TERM to the running command's
    process group, waits on it, and exits. As the front stops it whenever
    the body ends, however the body ends, no served command outlives the
    body.
- **Entry points:** the file, sourced by `scripts/audit` alone.

### Instance (`scripts/lib/instance/`)

- **Job:** as before; now carries a run's CPU weight to the setup (R22).
- **Interface:** `SOLIBRE_RUN_WEIGHT`, read from the environment: when set,
  only a step's `run` in the checkout's container (`runs.bash`) gets
  `--weight <n>`. The shared container's seed `run` (`seeds.bash`) and both
  `drop`s (`calls.bash`, `floor_df`) never do (spec D15): its image may not
  accept the option. A value other than a whole number
  from 1 to 10000 fails the call with `instance: SOLIBRE_RUN_WEIGHT must be
  a whole number from 1 to 10000`. New: `instance::run_weight <n>`: the
  setup's `weight --run <this run> <n>` in the checkout's container.
- **Entry points:** `instance.bash` and `scripts/instance`, as before.

### Step sandbox (`docker/step-sandbox/step-sandbox`)

- **Job:** as before; now gives a run's cgroup its CPU weight (R22, R32).
- **Interface:** `run` and `drop` take `--weight <n>`, checked as a whole
  number from 1 to 10000 like every option, before anything changes. Making
  `runs/<run>` with `mkdir`, not `mkdir -p`, tells the call that made it,
  and only that call writes `cpu.weight`; a run's later steps leave it.
  New command `weight --run <id> <n>`: makes `runs/<id>` when missing and
  writes `cpu.weight`. A refusal is status 125, as now.
- **Entry points:** its command line, as before.

### Inputs recorder (`tools/inputtrace/`)

- **Job:** run one program to its end under `ptrace` and print the digest
  of the program's inputs (the spec's Definitions), or why they're unknown
  (R27, R28, R30).
- **Depends on:** the standard library (`ctypes`, `os`, `hashlib`).
- **Interface:** `python -m tools.inputtrace --root <folder> --limit-ms <n>
  -- <program> [<argument>]...`. Status 0 with one stdout line `inputs
  <sha256>`; status 3 with `unknown <reason>`, the reason being `exit <n>`
  (128 plus the signal for a killed program), `timed out`, or what it
  couldn't do (`cannot read a path of process <pid>`, `cannot resolve
  descriptor <fd> of process <pid>`, `cannot resolve the working folder of
  process <pid>`, `cannot trace process <pid>`, `process <pid> changed its
  root or mounts`, `cannot read <path>`, `no syscall table for
  <machine>`); status 2 for usage. The program's stdout goes to stderr, so
  stdout holds only that line. On INT or TERM, the handler only records
  the signal; the trace loop then kills every tracee, reaps them, prints
  nothing on stdout and exits 128 plus the signal (command-line tools
  guide). `EXITKILL` ends the tracees should the recorder itself be killed.
  Now: mutation-build-reuse (design, Inputs recorder, Boundary rules). A
  second entry point is the library, `tools.inputtrace.library`
  (`trace_inputs`, `Values`, `input_lines`), which `tools/store/unit_records.py`
  alone imports.
- **Modules:**
  - `cli.py` (wiring): parses, picks the table by `os.uname().machine`,
    runs the trace, the core and the digest, prints.
  - `trace.py` (edge): forks a child that stops itself and execs; sets
    `TRACESYSGOOD`, `TRACEFORK`, `TRACEVFORK`, `TRACECLONE`, `TRACEEXEC`
    and `EXITKILL`; at each syscall stop reads the registers
    (`PTRACE_GET_SYSCALL_INFO`, which gives the number and the arguments on
    every architecture) and path strings (`process_vm_readv`), joins a
    relative path to its folder descriptor's or working folder's link in
    `/proc/<pid>/`, and notes success at the exit stop. After a syscall the
    tables mark as changing the root or mounts (`chroot`, `pivot_root`,
    `unshare`, `setns`, a `clone` with namespace flags) it compares the
    tracee's `/proc/<pid>/root` and mount namespace with its own; a change
    is unknown, as its paths can't be resolved. Past the limit it kills
    every tracee and reaps them.
  - `syscalls.py`: the one description of each syscall the recorder reads,
    by name, with its kind (`read`, `exec`, `list`, `stat`, `write`,
    `root`), argument positions and follow flag, and the decoding of a
    stop into a request.
  - `syscalls_aarch64.py`, `syscalls_x86_64.py` (one per architecture):
    only the numbers of those names.
  - `inputs.py` (core, pure): from the events and an `inside` predicate the
    wiring passes in, the inputs. A path any successful write-like call
    touched is no input; a failed call of any kind is `presence`; a
    successful read or exec is `content`, a listing `listing`, a stat
    `presence` (`presence-link` when it didn't follow). Only paths `inside`
    accepts count.
  - `digest.py` (edge): `inside` (the path, or what it resolves to, under
    the root) and the digest: per input, the content's SHA-256 (a folder's
    kind for an opened folder), the sorted names, or existence and kind by
    `stat` or `lstat`; the sorted lines' SHA-256.
- **Built libraries:** R30's "shared libraries the build made" count only
  because they lie inside the root: every `*_NATIVE_PREFIX` the Makefile
  sets is `$(CURDIR)/…`, that is under `/os`. A test in `audit.bats` fails
  when a `*_NATIVE_PREFIX` assignment in the Makefile doesn't start with
  `$(CURDIR)/` (or `$$(CURDIR)/`), so a prefix moved outside the root
  can't silently drop out of the key.
- **Entry points:** the package, run as `python -m tools.inputtrace`, by
  `MULL_PROGRAM` and its tests only; the tests, in `tools/inputtrace/tests/`, also
  import its modules, as fuzz-memory's design says for fuzzcheck.
  Now: mutation-build-reuse also uses `tools.inputtrace.library`, imported
  by `tools/store/unit_records.py` alone.

### Line rules (`scripts/check-lines.sh`)

New rules, each a `host_check` of the gate's `boundary_rules`:
`cpu-weight`, `pass-tag`, `inputs-entry` and `inputs-core-pure`
(see Boundary rules).

## Boundary types

- **Mode:** `GATE_MODE` and `ONLY_CHECK`, set once by `read_mode`.
- **Tree:** the 40-hex tree id `full_run_pass::clean_tree` prints, empty
  for a checkout that isn't clean.
- **Full-run pass entry:** a store record under `records key`'s key of the
  texts `full-run-pass` and the tree, holding one file, `tree`.
- **Request:** a numbered folder under `START_PRIORITY_DIR` holding
  `request` (NUL-separated: folder, `SOLIBRE_RUN`, command words) and the
  FIFOs `stdout`, `stderr` and `status`; its number on the request FIFO,
  NUL ended. Beside the requests, `runner.pid` holds the runner's pid.
- **Event** (recorder): an absolute path, a kind, whether it followed a
  final link, and whether the call succeeded. **Input:** a path and one of
  `content`, `listing`, `presence`, `presence-link`. **Digest text:** one
  line per input, `<access>\t<path>\t<value>`, sorted by path then access.
- **Pass key (Mull):** as gate-speed R12 has it, with the inputs' digest
  in place of `test-data.sum`'s bytes; `-` when the inputs are unknown.

## Flows

- **Commit run (R1, R3):** `select_bats` drops the heavy files with R3's
  lines; the rest as before.
- **`--only <name>` (R5 to R11):** `read_mode`, `set_names`, then the
  checks in order: each line skips unless it names the check; the named
  host check runs with nothing opened; a named step check opens the run
  first. At the end, no check run prints `no check named <name>` and exits
  2, before the slowest-steps summary; otherwise as any run.
- **Full run (R2, R16, R18):** `main` keeps `full_run_pass::clean_tree`
  first; runs every check, heavy jobs first, `c++ lint` reading the cache in
  a child worktree; after `finish_background`, with nothing failed, no
  `--only`, `CHECKOUT_KIND` not `gate`, and the clean tree now equal to the
  start's and not empty, `full_run_pass::record`.
- **Audit (R19 to R22, R32):** the front starts the runner and the body.
  The body's run gets weight 10 when its first step makes its cgroup; the
  nested `scripts/check --all` joins that run. `gate_step` reports `ok:
  gate (already passed on this tree)` when `already_passed`, else runs the
  full run, which leaves a pass. Each timed check: weight 100, the request,
  the front runs the command at its niceness in the body's run, weight
  10. Interrupted, the front ends the body, the runner and the served
  command's process group, and exits 128 plus the signal.
- **Mutating one program (R12 to R15, R27 to R31):** build; record; key;
  look up; mutate when no record matches or the inputs are unknown; score;
  record under the key unless it is `-`. A found record counts as reused,
  and the check's last result line gives the count (R35).
- **Trim (R33, R34):** sweep stages and trash; expire records unused 14
  days; scan; when over the cap, remove other entries oldest use first,
  never one used in the last hour.

## State and concurrency

- The full-run passes belong to `tools/store`; the gate only adds them and
  the trim's record expiry alone removes them. Expiry runs under the trim
  lock, as the size pass does, and a lookup that finds a record refreshes
  its stamp; a record expired between a lookup and its use is only a miss. Two full runs of one tree may both record:
  `record_pass` keeps the first.
- `open_run` runs in `main`'s shell before any step and before any
  background check forks, so the run, its holds and its cleanup stay the
  shell's.
- The start-priority runner runs one request at a time; the body sends one
  at a time. The front owns the body, the runner and each served command's
  process group: it stops the runner after the body has ended, and its
  `cleanup.sh` stop ends all three on every exit, so neither QEMU nor a
  step outlives an interrupted audit. `start_priority::run` never opens a
  FIFO once the runner is gone.
- The run's cgroup weight is the setup's: written when the run's cgroup is
  made and by `weight`; the body is the only caller of `weight`, and runs
  its checks one at a time (R32).
- The recorder's tracees are its own; it waits on them with `waitpid`
  without blocking, sleeping briefly between polls, so the limit and a
  signal are seen, and kills them all at the limit.

## Errors

- `scripts/check`: usage and an unknown name exit 2 (R5, R8). A failure to
  record the pass prints `could not record the full-run pass` on stderr and
  leaves the run's status as its checks made it: the pass only saves time.
- `scripts/audit`: a failed lookup is no pass, so the gate runs (R20). A
  weight that can't be set fails the timed check with its output. A gone
  runner or a missing status fails the timed check with status 1 and its
  `start priority:` line.
- Recorder: status 3 and the reason, which `MULL_PROGRAM` turns into R28's
  line; any other non-zero status gives the reason `recorder status <n>`
  in the same line, and the program is mutated (R13).
- Instance: a bad `SOLIBRE_RUN_WEIGHT` fails the step with its message.
- Setup: a bad `--weight` or `weight` value is refused with status 125.

## Dependencies

None new. `nice`, `mkfifo` and `ps` are POSIX on both hosts; `ctypes` is in
the image's Python. The change to `docker/step-sandbox/` rebuilds the
image and replaces each instance's container once (tools/Docker guide).

## Testing

Every test runs in the build image, but `tests/host`. New tests name
`Covers: gate-speed-3 R<n>`.

| File | Tests |
| --- | --- |
| `check_mode.bats` | R5's accepted forms and each refused one; `wants` |
| `check_only.bats` (new) | the gate with stand-in Instance and tools: for every name a `host_check` line in `scripts/check` registers, `--only <name>` passes with a stand-in Instance whose every call fails; `--only 'shell format'` and `--only 'shell lint'` open the run before the listing (R6, R10); a step before `open_run` fails with its message; and, in a scratch clone with no `docker` on the `PATH`, the real `--only 'bundle ids'` passes (R9); an unknown name exits 2 with nothing opened (R8); `shell lint` narrowed and with `--all` (R6); `sandbox` with and without `--all` (R7); the listing only for the shell checks, the shared open only for `sandbox`, the trim only for `tests` (R10); time lines, summary and statuses, `skipped:` lines only for `shell tests` (R11) |
| `check_bats_selection.bats` | commit runs no heavy file, whatever changed, with R3's lines; full runs all; static as before; R4's test |
| `check_bats_jobs.bats` | heavy jobs first, `noop_stand_ins.bats` among them (R2) |
| `check_cxx.bats` | `tidy_read` per mode and kind, and `TIDY_READ` reaching the step (R16) |
| `full_run_pass.bats` (new) | `clean_tree`; `record` then `found` on a scratch store; another tree not found; an unreadable store not found (R18, R20) |
| `check_full_run_pass.bats` (new) | the pass is left only when every R18 condition holds: one case per condition broken, and none removed |
| `audit.bats` | `already_passed` cases (R19, R20); `MULL_PROGRAM` with stand-in recorder and Mull: the digest in the key, a changed digest mutates (R12), `unknown` mutates with R28's line and records nothing (R13), unchanged lines (R14), `mull-runner`'s environment as before (R29); every Makefile `*_NATIVE_PREFIX` under `$(CURDIR)` (R30); with stand-in steps, R35's line last, counting reused programs, `0 of <m>` when none, present when a program fails, absent on an early return |
| `tools/store/tests/test_trim.py` | a record used 7 hours ago survives a trim over the cap that removes an object used 6.5 hours ago, 30 minutes after the record, and the over-cap line names pass records (R33); a record used 15 days ago goes and one used 13 days ago stays, under the cap and over it, and the expired count in `removed` (R34) |
| `start_priority.bats` (new) | a served command's niceness is the front's and the body's is 10 more, capped at 19 (`ps -o nice=`); stdout and stderr streamed each to its own stream, stderr never on stdout; statuses, 127 included; the body's status passed through; a TERM to the front ends the body and a served command's whole process group, leaves no process and exits 143; a gone runner fails `run` at once; an inherited `START_PRIORITY_DIR` is ignored (R21, R32) |
| `audit_priority.bats` (new) | `at_start_priority` sets 100, then 10 after a pass and a failure; the body has `SOLIBRE_RUN_WEIGHT=10`; the front's commands don't; `text_area_speed`'s stderr stays out of `RESULTS` (R22, R23, R32) |
| `instance_steps.bats` | `--weight` on every step of the checkout's container only with `SOLIBRE_RUN_WEIGHT`, and on no shared-container call; a bad value; `instance::run_weight` (R22) |
| `step_sandbox.bats`, `docker/step-sandbox/sandbox-tests` | a run's first step writes `cpu.weight`, later steps leave it, `weight` sets it, `drop --weight`, refused values, no weight without the option (R22) |
| `tools/inputtrace/tests/` (pytest, run by the gate's Python tests; new) | small C programs built in the test and traced for real: each of R15's changes changes the digest and a file outside the inputs doesn't; writes excluded; R30's paths, a link into the root and `lstat` of a link; forks, threads and execs followed; each R28 reason, a timed-out run leaving no process; a TERM to the recorder leaving no process, nothing on stdout and status 143; an ASan program with `detect_leaks=0`; each architecture's table against the image's `unistd` headers (R27, R28, R30) |
| `check_lines.bats` | each new rule's matches and non-matches |
| `readme.bats` | R24's sentences, R25's list and terms, R26's `Now:` lines and rows, R36's sentences |

The tests trace in plain steps, whose default capabilities and seccomp
profile allow tracing a child (research/mutation-inputs.md). The x86_64
table is checked against headers only: QEMU's user emulation can't trace.

**Measurements** (`measurements.md`): Q1 to Q7 at the finish, each as the
spec's Quality requirements say, three warm runs on the M4 and the median,
against `.vibes/gate-speed-3/baseline-audit.log`. Should Q5's host checks
miss 5 s, the file lists move into the commands of the checks that use
them; should Q3 miss, the recorder takes seccomp-filtered stops.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Gate (`HEAVY_BATS`, `select_bats`), `noop_stand_ins.bats` |
| R2 | Gate (`select_bats`, `bats_jobs`) |
| R3 | Gate (`select_bats`) |
| R4 | `check_bats_selection.bats` |
| R5 | Gate (`read_mode`) |
| R6 | Gate (`read_mode`, `check`) |
| R7 | Gate (`runs_sandbox_tests`, `select_bats`) |
| R8 | Gate (`check`, `host_check`, `background`, `open_run`, `only_check_ran`) |
| R9 | Gate (`host_check`, `open_run`) |
| R10 | Gate (`open_run`, `wants`, `runs_sandbox_tests`) |
| R11 | Gate (`main`, `select_bats`, `leave_full_run_pass`) |
| R12 | Audit (`MULL_PROGRAM`), Inputs recorder |
| R13 | Audit (`MULL_PROGRAM`, `MULL_SCORE`) |
| R14 | Audit (`mutate_program`) |
| R15 | Inputs recorder (`inputs.py`, `digest.py`) |
| R16 | Gate (`set_names`, `tidy_read`, `cxx_lint_group`) |
| R17 | Gate (`tidy_read`); `tidy-cached.sh` unchanged |
| R18 | Gate (`leave_full_run_pass`), Full-run pass |
| R19 | Audit (`already_passed`, `gate_step`), Full-run pass |
| R20 | Audit (`already_passed`), Full-run pass (`found`) |
| R21 | Audit (`main`), Start priority (`launch`) |
| R22 | Audit (`main`), Instance, Step sandbox |
| R23 | Gate (sets no weight), Instance (no weight without the variable) |
| R24 | README, Gate and Audit opening comments, `readme.bats` |
| R25 | `docs/README.md`, `GLOSSARY.md` (already holds both terms), `readme.bats` |
| R26 | gate-speed, gate-speed-2 and shared-store specs, `readme.bats` |
| R27 | Audit (`MULL_PROGRAM`), Inputs recorder (`trace.py`, syscall tables) |
| R28 | Inputs recorder (`trace.py`, `cli.py`), Audit (`MULL_PROGRAM`) |
| R29 | Audit (`MULL_PROGRAM`) |
| R30 | Inputs recorder (`inputs.py`, `digest.py`) |
| R31 | Audit (`MULL_PROGRAM`: key unchanged but the digest) |
| R32 | Audit (`at_start_priority`), Start priority, Instance (`run_weight`), Step sandbox (`weight`) |
| R33 | Store trim (`_remove_entries`; the CLI's over-cap line) |
| R34 | Store trim (`_expire_records`, `RECORD_EXPIRY_SECONDS`) |
| R35 | Audit (`mutate_program`, `mutate_c_programs`) |
| R36 | README, `GLOSSARY.md` (Store, already updated), `readme.bats` |
| Q1 | Full-run pass, Audit; measurements |
| Q2 | Gate (`tidy_read`); measurements |
| Q3 | Inputs recorder, Audit, Store trim; measurements |
| Q4 | Gate (`HEAVY_BATS`); measurements |
| Q5 | Gate (`host_check`, `open_run`); measurements |
| Q6 | Instance, Step sandbox; measurements |
| Q7 | Audit (`at_start_priority`); measurements |

## Boundary rules

- Only the step sandbox writes a cgroup's weight: `check-lines.sh
  cpu-weight` finds `cpu[.]weight` in the Makefile, `scripts/` and
  `docker/` outside `docker/step-sandbox/`.
- Only `scripts/full-run-pass.sh` spells the pass's tag: `pass-tag` finds
  `full-run-pass` not followed by `.` in the Makefile, `scripts/` and
  `tools/` outside that file and `scripts/check-lines.sh`, which holds the
  rule's own pattern.
- Only `scripts/audit` and the package's own tests run the recorder:
  `inputs-entry` finds `tools[./]inputtrace[./]` and `-m
  tools.inputtrace` in the Makefile, `scripts/`, `tools/` and `tests/`
  outside `tools/inputtrace/`, `scripts/audit`, `scripts/check`,
  `tools/inputtrace/tests/`, `tests/scripts/audit.bats` and
  `tests/scripts/check_lines.bats`. Now: mutation-build-reuse (design,
  Inputs recorder, Boundary rules): it also finds the package form, and its
  one allowance is the line `from tools.inputtrace import library` in
  `tools/store/unit_records.py`, the library entry point
  `tools.inputtrace.library`. Now: mutation-scope (design, Boundary
  rules): the recorder's text is in `scripts/mutation-steps.sh`, sourced
  only by `scripts/audit`, and `scripts/mutation` reaches it through
  `scripts/audit`; the rule leaves out `scripts/mutation-steps.sh` in
  place of `scripts/audit`, which is checked again.
- The recorder's core imports only pure modules: `inputs-core-pure`, as
  `fuzz-core-pure`, over `tools/inputtrace/inputs.py`; it may import
  `__future__`, `collections.abc`, `dataclasses`, `enum` and `typing`.
- Only `scripts/audit` sources `start-priority.sh`, and only
  `scripts/check` and `scripts/audit` source `full-run-pass.sh`: a test in
  `start_priority.bats` and one in `full_run_pass.bats` fail when `git
  grep` finds another file sourcing them; the existing `instance-entry`
  rule keeps both off Instance's `internal/`.
  Now: mutation-scope (design, Boundary rules): `scripts/mutation` reaches
  `start-priority.sh` only through `scripts/audit` (`audit_run`), which
  sources it.
- Only `select_bats`, `bats_jobs`, `bats_file_jobs` and the tests read
  `HEAVY_BATS`, `STATIC_BATS`, `BATS_SHARDS` and `BATS_DOCKER_OPTIONS`: a
  test in `check_bats_selection.bats` fails when `scripts/check` names one
  elsewhere.
- Outside each component, code and its tests use only its entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-10 | Audit, Start priority, Inputs recorder, Testing, Boundary rules | The design now describes the built structure: the folder is the body's last argument and the body a process group; `PTRACE_GET_SYSCALL_INFO` with a shared `syscalls.py`; waits by `waitpid` polling; tests in `tools/inputtrace/tests/`; the `inputs-entry` rule's real exclusions; the Makefile lists `tools/inputtrace/tests/` among the Python tests | architecture-reviewer 1, spec-reviewer 1 |
| 2026-12-11 | Instance, Start priority, Testing | The weight goes only to a checkout's container steps, never to the shared container's seed `run` or `drop`s; the Instance interface, overview and Testing row say so | spec D15, architecture-reviewer 1, spec-reviewer 1 |
| 2026-12-11 | Kind of software, Approach, Audit, Store trim (new), Flows, State and concurrency, Testing, Traceability | The trim expires records after 14 days unused and its size pass skips them, and the over-cap line names them; `mutate_c_programs` appends the reuse count | spec R33 to R36, D16: Q3 missed because the trim evicted the Mull records (`.vibes/gate-speed-3/diagnosis-reuse.md`) |
| 2026-12-12 | Inputs recorder, Boundary rules | Now: mutation-build-reuse (design, Inputs recorder, Boundary rules): the recorder's library entry point `tools.inputtrace.library` is named in its entry points and in the `inputs-entry` rule, whose one allowance is `tools/store/unit_records.py` | mutation-build-reuse R15 |
| 2026-12-12 | Boundary rules | Now: mutation-scope (design, Boundary rules): the `inputs-entry` rule leaves out `scripts/mutation-steps.sh`, which holds the recorder's text, in place of `scripts/audit` | mutation-scope R23 |
| 2026-12-12 | Boundary rules | Now: mutation-scope (design, Boundary rules): `scripts/mutation` reaches `start-priority.sh` only through `scripts/audit` (`audit_run`), so the rule that only `scripts/audit` sources it holds | mutation-scope R23 |
| 2026-12-13 | Inputs recorder (`tools/inputtrace/`), Testing, Boundary rules, Change log | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R25. |
