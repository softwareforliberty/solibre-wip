# Design: step-log

Spec: `docs/specs/step-log/spec.md`. Terms are the glossary's and the
spec's. Builds on two-instances' design and on fuzz-memory's, which
changes only the fuzz check (a `make` step through `instance::step`) and
touches nothing here.

## Kind of software

Scripts and build tooling (`architecture/README.md`, "anything else"), as
two-instances: host Bash and POSIX sh, the image's POSIX sh Step sandbox,
an awk program. The project's pattern holds: each concern in one script,
its rules as `scripts/check-lines.sh` rules with a breach in
`scripts/breaches/`.

## Approach

A checkout instance's logged step costs no extra `docker exec` (Q1): Instance
passes the step's name and the host's clock to `step-sandbox run`, and the
setup, which already waits for the step, writes the start line before it
starts `bwrap` and the end line in the trap it already runs on every exit
(R1, R6). Every other timed item (hold waits, image builds, shared-instance
steps) is rare, so Instance writes each of its lines with one `docker exec
<checkout container> step-sandbox log <line>`, ignoring a failure (R4, R7).
Only the sandbox opens `logs/` (R20); it appends under `flock`, rotating at
4 MiB (R5, R8).

**The host's clock (spec Interfaces):** every time in the log is the host's.
For a sandboxed step Instance passes the host's epoch seconds and its UTC
offset in seconds, read with Bash's `printf '%(%s)T'` and `'%(%z)T'` (no
fork); the setup prints `date -u -d @<epoch + offset + elapsed>`, where
elapsed is the difference of the container's own uptime (`/proc/uptime`,
read with the shell's `read`, so no process starts) between start and end. Only that difference comes from the VM's clock, so its offset from
the host's never shows. Host-written lines use `step::start` and `step::end`
of `scripts/step-times.sh`, the host's `date`.

**Long steps on stderr (R10):** for each logged step but `--tty` ones, the
shell that starts it opens a pipe to a timer, a process substitution whose
stdout is `/dev/null`. The timer `read -t 5`s the pipe: a status or end of
file within 5 s means the step ended, and it prints nothing; on the timeout
it prints the start line with the step's start time, then blocks on `read`
and prints `ok` or `failed` from the status the shell writes when the step
ends, or `failed` at end of file, which is what it reads when the shell dies
by any signal without writing one, once the step's `docker exec`, which
holds the pipe too, has ended. One fork per step, no sleep process, no
polling loop, and nothing left behind.

**POSIX sh form (R11):** `scripts/run-times.sh` gains `step_timed <name>
<command>...`, which prints the start and end lines on stderr and returns
the command's status; `run_timed` prints through the same two helpers, so
the sh copy of the format is in one place. `build-image.sh` sources it and
wraps each `docker build` it runs.

Alternatives considered:

- **Instance writing every line with `docker exec`:** two more execs a step,
  50 to 100 ms each, across a gate's hundreds of steps: past Q1's 3%.
- **The setup's own clock for times:** the container may be UTC and the
  VM's clock may drift from the host's; the spec asks for the host's local
  time, as `step::timed` prints.
- **A host-side log** beside the hold records: settled by the spec's
  Unattended decision (work volume).
- **A `sleep 5 &` timer killed at the step's end:** leaves an orphan `sleep`
  when the timer is killed, and prints no end line when the shell dies by a
  signal without a trap, as in `scripts/check`'s background jobs.

Unattended decision: no decision record. Nothing here is hard to reverse:
the log is a file the next task can move, and record 0007 already says only
image code runs outside a step's sandbox.

A checkout step's end line is its setup's, as R6 says: a joined command's
or a SIGKILLed shell's step runs on in the container (as two-instances
already has it) and the setup writes the end line when the step ends or
its run is ended (`end-run`, by the owner's close or a later reap).

Unattended decision: `end-run` waits up to 5 s for the run's setups to
finish (their step records gone) before it removes the run's folders, so
R6's end lines are in the log before the interrupted shell exits. Not
chosen: no wait, which leaves the lines a few milliseconds late.

## Components

### Time lines (host, existing)

- **Job:** the one place on the host that spells the time line's format:
  `scripts/step-times.sh` for Bash, `scripts/run-times.sh` for POSIX sh
  (R12).
- **Changes:** `step-times.sh` gains `step::start_at <date time> <name>`,
  which `step::start` calls with `step::now`, and an include guard, so a
  script that sources it twice (Instance and `scripts/check`) keeps its
  `readonly` and `step_seconds`. `run-times.sh` gains `step_timed`; both
  print byte for byte as today.
- **Entry points:** the two files, sourced.

### Image builder (existing)

- **Job:** as two-instances, and R11: sources `run-times.sh` and runs each
  `docker build` under `step_timed` (names in R11). A tag it already has,
  `--print-tag`, and its stdout are as today.
- **Entry points:** `scripts/build-image.sh`.

### Instance (existing): Step log, a new internal part

- **Job:** form each step-log name, keep this shell's open timed items, have
  the sandbox write their lines, run the long-step timer, and read the log
  (R1 to R4, R6, R7, R10, R13).
- **Depends on:** Time lines (`step-times.sh`), the Step sandbox (by
  `docker exec` only), Docker names.
- **Interface,** internal (`internal/steplog.bash`, `_instance::`):
  - `_instance::log_name <type> <kind or ''> <words>...`: sets
    `_INSTANCE_LOG_NAME` to `step|wait|build <run id> <item id> ...` and
    prints nothing, so its count stays in the calling shell, and
    `_instance::log_clock` sets `_INSTANCE_LOG_AT` and `_INSTANCE_LOG_ZONE`;
    the item id is `<epoch>-<BASHPID
    zero-padded to 7 digits><n>`, `n` this shell's counter: 7 digits hold
    any pid of macOS (99,998) or Linux (`pid_max` at most 4,194,304), so
    the fixed-width pid field keeps ids distinct, and parallel subshells
    never clash; the command joined by spaces, tab, newline and CR made spaces,
    cut to 297 characters and `...` past 300.
  - `_instance::item_begin <name>` / `_instance::item_end <status>`:
    host-written items; writes the line by `_instance::log_line`, and keeps
    the item in `_INSTANCE_ITEMS` until it ends. In a subshell (`BASHPID`
    is not the pid that registered close, as in `$(_instance::store …)`
    or a pipeline), `item_begin` first, once per subshell, empties the
    `_INSTANCE_ITEMS` it inherited (the parent ends those) and installs
    INT, TERM and HUP traps that end only the items this subshell began
    `failed` and exit 128 plus the signal's number (R6), so no item gets
    two end lines.
  - `_instance::log_line <line>`: `docker exec <checkout container>
    step-sandbox log <line>`, stderr and status dropped. Before the first
    write of a shell it checks the container runs and belongs (R2's label,
    `_instance::check_belongs`), and remembers only a yes.
  - `_instance::timer_open <command words>` / `_instance::timer_close
    <status>`: R10's timer.
  - `instance::close` first ends every open item `failed` and closes every
    open timer with a failed status (R6, R10).
- **Where items are made:** `_instance::step`, every kind (sandbox-written:
  it passes `--log-name`, `--log-at` and `--log-zone`); `_instance::call_run` (one `shared` step for the
  caller's command, around the command only, not the folder's set-up);
  `_instance::seed_step` (kind `seed`, host-written, as the shared container
  has no step log); `_instance::build_image` but `--print-tag` (`build`);
  `_instance::hold`'s first wait (`wait`, `ok` once taken, `failed` on
  return without it).
- **Interface,** public: `instance::log` and the verb `scripts/instance
  log` (R13): opens nothing, like `floor-df`; prints `instance: <container>
  is not running; no step log to read` and returns 3 when the container is
  not running, R2's line and 1 when it belongs elsewhere, else `docker exec
  <container> step-sandbox log-read`.
- **Entry points:** unchanged: `scripts/lib/instance/instance.bash` and
  `scripts/instance`.

### Step sandbox (existing)

- **Job,** added: write and read the step log (R5, R8, R9, R20).
- **Interface,** added:
  - `run ... --log-name <name> --log-at <epoch> --log-zone <seconds>`: all
    three or none, else a refusal, and refused in the shared instance
    (`check_mode_allows`), so no way into the sandbox writes a log there.
    Its `--dry-run` also prints, last, the start line it would write. After
    every check passes, the setup
    writes the start line, then starts the step; `end_step` (its EXIT trap,
    so after INT, HUP, TERM and `cgroup.kill` too) writes the end line from
    the exit status first, then removes the step's record.
  - `log <line>`: appends one line. Refused (125) unless it matches the
    time line's pattern, holds no newline or CR and is at most 4,000 bytes;
    and in the shared instance.
  - `log-read`: prints `steps.log.1` then `steps.log`, each if it exists;
    refused in the shared instance.
  - A write takes `flock` on `/work/logs/.lock`, moves `steps.log` over
    `steps.log.1` when the line would take it past 4,194,304 bytes (not
    checked for a step's end line, spec R8), and appends with one `printf`. A failed write ends `log` with 1 and is
    ignored by `run`.
  - `empty` refuses `/work/logs`; `--work-bind` refuses a source of `logs`
    or under it, so no step sees the log (R9).
  - `end-run` waits up to 5 s for the run's step records to go before
    removing its folders (Approach).
- **Entry points:** unchanged.

### Step log summariser (new)

- **Job:** R14 to R18.
- **Depends on:** `scripts/instance log` (through the existing
  `INSTANCE_CLI` seam, as `scripts/check` and prune reach it), awk.
- **Interface:** `scripts/step-log [--run <id>] [<file>...]`: the edge, in
  Bash: parses options, checks every file is readable first (R17), then
  streams the files, or `scripts/instance log`'s output, into the core.
  `scripts/lib/step-log/summary.awk`: the core: reads lines, prints the
  four sections (spec Interfaces); pure, no I/O but stdin and stdout, `-v
  run=<id>` for R16.
- **Entry points:** `scripts/step-log`. `summary.awk` is internal.

## Boundary types

- **Sandbox label:** the image's label `org.solibre.step-log`, whose
  value `1` says its sandbox takes `--log-*`, `log` and `log-read`.
  `scripts/build-image.sh` sets it from `docker/instance/step-log` of
  the inputs it builds, so an image of older inputs has none. Instance reads
  it from the checkout's container (`docker container inspect` shows the
  image's labels) when it fills from the container, and passes the log
  options, writes `log` lines and reads `log-read` only when it is there:
  the host and the image are deployed apart, so the host never assumes the
  sandbox of a running container is its tree's.
- **Step-log name:** a string formed only by `_instance::log_name`; parsed
  only by `summary.awk` (R15's shapes).
- **Time line:** formed by `step::start_at`/`step::end`, `run-times.sh`'s
  helpers, and the Step sandbox (image code, which can't source the host's
  files); parsed by `step::live`/`step::lines` (unchanged) and
  `summary.awk`. A contract test holds the four producers to one reader.
- **Clock pair:** `--log-at` epoch seconds and `--log-zone` signed seconds,
  host to sandbox, checked as integers by the sandbox.

## Flows

1. **Checkout step** (R1, R5, R6, R10): `_instance::step` ensures vendor
   folders, reads the clock, forms the name, opens the timer (not `--tty`),
   runs `docker exec ... run --log-* -- <command>`; the setup writes start,
   runs, writes end in `end_step`; the host writes the status to the
   timer and closes it.
2. **Shared step, seed step** (R1, R4, R10): `item_begin`, timer, the
   command, `item_end`, timer close; lines reach the checkout's log only
   when its container runs and belongs.
3. **Hold wait** (R2): `_instance::hold` on its first status 3 prints R16's
   line as today and `item_begin wait ...`; on taking the hold `item_end 0`;
   on a failed return `item_end 1`.
4. **Image build** (R3, R11): `_instance::build_image` but `--print-tag`
   wraps the call in `item_begin build ...`/`item_end`; `build-image.sh`
   prints its own lines on stderr.
5. **Interrupt** (R6): in a subshell with open items, its own traps end
   them `failed` and exit; in the shell that opened, cleanup runs
   `instance::close`: open items end `failed`, timers get a failed status,
   then, when it owns the run, `end-run` kills the run's steps and waits
   for their setups' end lines. A joined command owns no run: its steps'
   setups write their end lines when the steps end or the run is ended.
6. **Read and summarise** (R13 to R18): `scripts/step-log` →
   `scripts/instance log` → `step-sandbox log-read` → `summary.awk`.

## State and concurrency

- The step log: owned by the Step sandbox; every write under `flock` on
  `/work/logs/.lock`, so concurrent setups and `log` calls, rotation
  included, never split or lose a line (R5, R8).
- Open items and timers: per shell, in `_INSTANCE_ITEMS` and the timer's
  file descriptor; a subshell has its own (BASHPID in item ids), owned by
  the traps `item_begin` installs there; the shell that registered close
  owns its own through `instance::close`.
- No hold is taken to log, so logging adds nothing to the hold order.

## Errors

- A line that can't be written is dropped: `log_line` ignores the exec's
  status and stderr; the setup ignores a failed write (R7).
- A bad log option or line is a sandbox refusal (125), as for every other
  option: a host bug, caught by Instance's tests.
- `scripts/instance log` and `scripts/step-log`: the spec's messages and
  statuses (R13, R17).

## Dependencies

None new: `flock`, GNU `date` and `awk` are in the image and on the host
already (macOS's awk for `summary.awk`, which uses only POSIX awk).

## Testing

- **Time lines, Image builder:** `tests/scripts/step_times.bats`,
  `run_times.bats` (byte-for-byte output, `step_timed`),
  `build_image.bats` with a fake `docker` (R11).
- **Instance:** `instance_steps.bats` and siblings with the fake `docker` of
  `instance_support.bash`, which records each exec: the `--log-*` options
  and name of a step, `log` lines for waits, builds and shared steps, none
  when the container isn't running or belongs elsewhere, failed lines on
  INT, the timer's lines with a fake step that sleeps past a timeout the
  test shortens through a seam `SOLIBRE_LONG_STEP` (seconds, tests only).
- **Step sandbox:** `tests/scripts/step_sandbox.bats` for the refusals and
  the dry run's options; the writing, rotation, concurrency (R5's six
  steps × 100) and `end-run`'s wait in the sandbox tests
  (`docker/step-sandbox/tests/sandbox.bats`), which run in a container, in
  `scripts/check --all`'s `sandbox` check.
- **Summariser:** `tests/scripts/step_log.bats` through `scripts/step-log`,
  with fixture files; Q2 by an 8 MiB generated file under 10 s.
- **Contract:** `tests/scripts/time_lines.bats` feeds each producer's lines
  (both host libraries, an Instance name, and the start line `run
  --dry-run --log-*` prints) to `step-log` and to `step::live`.
- **Q1:** measured, not tested: a no-change gate run in a gate copy, median
  of three warm runs, before and after (the plan's last entry).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Instance (Step log), Step sandbox |
| R2 | Instance (Step log, holds) |
| R3 | Instance (Step log, lifecycle) |
| R4 | Instance (`log_line`) |
| R5 | Step sandbox |
| R6 | Instance (`close`), Step sandbox (`end_step`, `end-run`) |
| R7 | Instance (`log_line`), Step sandbox |
| R8 | Step sandbox |
| R9 | Step sandbox (`empty`, `--work-bind`) |
| R10 | Instance (timer), Time lines |
| R11 | Image builder, Time lines (`run-times.sh`) |
| R12 | Time lines |
| R13 | Instance (`instance::log`), Step sandbox (`log-read`) |
| R14 | Step log summariser |
| R15 | Step log summariser (`summary.awk`) |
| R16 | Step log summariser |
| R17 | Step log summariser (edge) |
| R18 | Step log summariser |
| R19 | Documents: README, `docs/README.md`, `GLOSSARY.md`, two-instances |
| R20 | Step sandbox, rule `step-log-file` |
| Q1 | Approach (in-sandbox lines), measured |
| Q2 | Step log summariser, `step_log.bats` |

## Boundary rules

Each a `scripts/check-lines.sh` rule run by `scripts/check`, with a breach
in `scripts/breaches/` that `bin/rules-bite` proves bites.

- **`step-log-file`:** in `scripts/`, the Makefile and `docker/`, only the
  Step sandbox spells `steps.log` or `/work/logs` (R20). Breach: a `cat
  /work/logs/steps.log` in `scripts/lib/instance/internal/runs.bash`.
- **`time-line-format`:** only `scripts/step-times.sh`,
  `scripts/run-times.sh` and the Step sandbox spell a time line's printf
  (a `printf` line holding `] start: ` or `failed (%`). Breached today by
  `scripts/smoke-test.sh`'s boot lines (out of scope), disabled for that
  file alone with a comment naming the fix: print them through
  `step-times.sh`. Breach: a `printf '[%s] start: %s'` in
  `internal/steplog.bash`.
- **`step-log-entry`:** only `scripts/step-log` spells `summary.awk`.
  Breach: `awk -f scripts/lib/step-log/summary.awk` in `scripts/check`.
- `docker-exec`, `shared-drop`, `instance-entry` and `sandbox-privilege`
  keep their meaning and cover `internal/steplog.bash` and the sandbox's
  new commands.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-05 | Instance | `item_begin` installs INT, TERM and HUP traps in a subshell that end its open items `failed`; flow 5 and State say who ends what | architecture-reviewer 1, design round 1 |
| 2026-12-05 | Approach, flows | The setup-writes-the-end-line reading moves into spec R6; the design points at it | architecture-reviewer 2, design round 1 |
| 2026-12-05 | Step sandbox | `run --dry-run --log-*` prints the start line it would write, for the contract test | architecture-reviewer 3, design round 1 |
| 2026-12-05 | Step sandbox | `run --log-*` refused in the shared instance | architecture-reviewer 4, design round 1 |
| 2026-12-05 | Instance | Item id's pid field zero-padded to 7 digits | architecture-reviewer 5, design round 1 |
| 2026-12-05 | Instance | A subshell's `item_begin` empties the inherited item list, so its traps end only its own items | architecture-reviewer 1, design round 2 |
| 2026-12-06 | Instance, Time lines | The traps of a subshell's items, the timer's ignored signals and its ignored SIGPIPE are set by `cleanup_on_signal`, `cleanup_ignore_signals` and `cleanup_ignore_pipe`, new in `scripts/cleanup.sh`, as the rule `cleanup-trap` (shared-store R4) lets only that file set a trap | build, batch 3 entry 5 |
| 2026-12-06 | Instance | The timer's pipe is inherited by the step's `docker exec`, not closed for it: a redirection that closes it is still in effect when a signal's trap runs, so the trap could not write to the timer. The timer's last line is the status the shell writes, or the end of file once every holder is gone | build, batch 3 entry 6 |
| 2026-12-06 | Instance | `_instance::log_name` sets `_INSTANCE_LOG_NAME` instead of printing, as its count would be lost in the command substitution that read it; `_instance::log_clock` added | build, batch 3 entry 1 |
| 2026-12-06 | Instance, Step sandbox, Image builder | Sandbox label `org.solibre.step-log`: Instance passes `--log-*` and uses `log` and `log-read` only for a container whose image has it | architecture-reviewer 1, rebuild round 1 |
| 2026-12-06 | Time lines, Instance | The timer comment says the pipe is held by the shell and the step's `docker exec`; a SIGKILLed shell's `failed` line comes when the exec ends (spec R10) | architecture-reviewer 2, spec-reviewer 3, rebuild round 1 |
| 2026-12-06 | Step sandbox | A step's elapsed seconds come from `/proc/uptime`, its lines are written under the lock in the current shell, the folder is made only when missing, and a step's end line skips the size check | performance-reviewer 1, rebuild round 1 |
