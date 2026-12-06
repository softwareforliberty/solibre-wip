# Spec: step-log

## Summary

Only the gate's and the audit's own checks say when they start and end
(`step::timed`, `scripts/step-times.sh`); Instance, the step sandbox and
`scripts/build-image.sh` say nothing, so a stalled run has to be pieced
together from process ages and file times. This task has Instance time
every step it starts, every hold wait and every image build it asks for,
in a capped step log per checkout in its work volume, in the line format
`step::timed` already prints; prints a long step's start and end on
stderr; times `build-image.sh`'s builds; and adds `scripts/step-log`,
which summarises any file of those lines. Developers, vibes' builders and
whoever reads a stalled run's output use it. It builds on fuzz-memory,
which is built first.

## Scope

**In scope:**

- `scripts/lib/instance/` and `scripts/instance` (a new verb `log`),
  `docker/step-sandbox/step-sandbox` where the design needs it,
  `scripts/build-image.sh`, a new `scripts/step-log`, and their bats tests.
- `README.md`, `docs/README.md`, `GLOSSARY.md` (at build time) and a change
  log row in two-instances (R19).

**Out of scope:**

- Timing scripts that start no step through Instance (`smoke-test.sh`,
  `fill-vendor.sh`, `prune-checkouts.sh`'s own lines and the rest the idea
  lists): their steps are logged, their own run is not.
- The commit gate's `runs.log`, and how Q3-style speed measurements are
  taken (Assumptions).
- What `step::timed`, `step::run`, `step::print_slowest` and `run_timed`
  print, which stays byte for byte as today (R12).
- R16's `waiting for` line of two-instances, which stays as it is.

## Definitions

- **Instance, shared instance, checkout instance, work volume, step,
  sandbox, gate copy, child worktree:** see the glossary.
- **Time line:** a line in the format of Interfaces, which `step::timed`,
  `step::run` and `run_timed` print today: a start line or an end line,
  with any number of leading spaces. New glossary term.
- **Step log:** the file `logs/steps.log` of a checkout instance's work
  volume, and its previous part `logs/steps.log.1` (R8). New glossary term.
- **Timed item:** one thing the step log times: a logged step, a hold wait
  or an image build. It has a start line, and once it ends an end line,
  both with the same name. (Not a Store entry.)
- **Logged step:** each step Instance starts for a script or make target:
  each `scripts/instance step` (`instance::step`), and each command it
  runs in the shared instance for a caller (a shared call, a scan,
  publishing a root filesystem, a Store or vendor-fill command, the seed
  build), counted as one step whatever set-up runs around it. The shared
  instance's unsandboxed commands are logged as steps, as two-instances
  R17 calls them, though the glossary's Step names only sandboxed ones.
  Not: the sandbox's own commands (`init`, `empty`, `open-view`,
  `end-run`, `vendor-in-use`), the sandbox tests, or the `docker`
  commands Instance runs itself.
- **Hold wait:** the time a run or command waits for a hold, from when it
  prints two-instances R16's `waiting for` line to when it takes the hold
  or gives up.
- **Image build:** each call Instance makes to `scripts/build-image.sh`
  but `--print-tag`.
- **Run id:** the id Instance keys a run's steps by (the Run handle's): the
  same for every step of a run and of the commands it starts; a command
  started under no run has its own.
- **The line's checkout:** the checkout whose checkout instance the run or
  command uses: its own, or for a gate copy or child worktree its
  checkout or parent (two-instances R2, R12, R13). For a step run in the
  shared instance, it is the calling run's or command's checkout, never
  the shared instance: nothing of the step log is in the store.
- **Long step:** a logged step still running 5 seconds after it started.

## Requirements

### The step log

- **R1:** Instance writes a timed item's start line when a logged step starts,
  and its end line when it ends: `ok` when its status is 0, `failed`
  otherwise, with its whole seconds of wall time from start to end.
- **R2:** Instance writes a hold wait's start line when it begins, and its
  end line when it ends: `ok` once it takes the hold, `failed` when it
  ends without it, as when its run is interrupted.
- **R3:** Instance writes an image build's start line before it calls
  `scripts/build-image.sh` and its end line after, `ok` or `failed` by the
  call's status, whether or not the call found the image there already.
- **R4:** A line goes to the step log of the line's checkout when that
  checkout's container is running at the moment the line is due, and
  otherwise nowhere. Instance never creates, starts or replaces a container
  to write a line. Acceptance: the hold waits and image build of a run that
  creates its checkout's instance are not logged; once the container runs,
  its steps are. The seed build runs while a new checkout instance is
  being created, so its lines are almost never logged.
- **R5:** Each line is written whole, never split or mixed with another,
  however many steps, runs and commands write at once. Acceptance: six
  steps run at once, each 100 times, leave 1,200 time lines in the step
  log, each start line with its end line.
- **R6:** A run or command ended by INT, TERM or HUP writes a `failed` end
  line, before it exits, for each of its hold waits, image builds and
  shared-instance steps that had started and not ended, in any subshell of
  it. A checkout instance's logged step has its end line written by its
  sandbox setup, the process this requirement means for it: when the step
  ends, with its status, or when its run is ended (by the run's owner, or
  by a later command that finds the owner gone), `failed`; so a joined
  command's or a SIGKILLed shell's step gets its end line then. A timed
  item whose writing process is killed with SIGKILL, or whose container
  stops, keeps its start line with no end line, and nothing writes one
  later: ending the run writes no line itself, so a step whose setup alone
  was killed with SIGKILL keeps its start line alone.
- **R7:** Logging never changes a step's exit status or its stdout, nor its
  stderr but by R10 and R11. A line that can't be written, as on a full
  disk, is dropped with nothing printed, and the step runs as it would
  unlogged. This holds when the checkout's container still runs an image
  from before this task, as after switching branches: its steps run
  unlogged, with no refusal and no change of status, and `scripts/instance
  log` says on stderr that the image has no step log and exits 3.
- **R8:** Before a line would take `steps.log` past 4 MiB (4,194,304
  bytes), `steps.log` replaces `steps.log.1` and a new `steps.log` starts
  with that line. The end lines of logged steps are not checked, to keep a
  step's cost small: each may take `steps.log` past 4 MiB by its own
  length (at most 4,000 bytes), and the next checked line then rotates it. No line is lost or split by
  this, however many write at once.
- **R9:** The step log is in the work volume's `logs/` folder, which
  two-instances R26 gains: no run or command empties or holds it, nothing
  waits for it, no step sees it (two-instances R20's paths are unchanged),
  and it goes only with the work volume (two-instances R30, R31). `make
  clean` in a child worktree leaves it.
- **R20:** Only the image's sandbox wrapper (`docker/step-sandbox/
  step-sandbox`) writes and reads the step log in the container, so R13's
  read goes through it too, running no file of a checkout and taking each
  line as data, so no process but those
  two-instances R17 allows runs outside a step's sandbox (record 0007).

### On stderr

- **R10:** A long step prints its start line on stderr 5 seconds after it
  started, with its start time, and its end line on stderr when it ends,
  each named with its command only (Interfaces); a step that ends sooner
  prints neither. A step run with `--tty` prints neither. These lines are
  the host's: when the shell that started a long step is ended by INT,
  TERM or HUP, before the step ends, the host prints its `failed` end line
  on stderr then; when it dies otherwise (SIGKILL, or a subshell with no
  trap killed by a signal), the host prints it once the step's own
  `docker exec` has ended too, which is when the step ends, since R6 has a
  killed shell's step run on, and the line reads `failed` even if the step
  then passes. An end line the setup writes to the
  step log later (R6) prints nothing on stderr. R10's lines print
  whether or not R4 lets the step log take them. No time line
  Instance prints ever goes to stdout. Acceptance: inside a gate check,
  which shows the time lines of its output indented (`step::live`), a
  45-second `make build` step shows `[...] start: make build` and `[...]
  ok: make build (45 s)`.

### Image builds

- **R11:** `scripts/build-image.sh` prints a start line on stderr before
  each `docker build` it runs and an end line after, named `build <tag>`
  for the dev and amd64 images, `build <amd64 tag> root filesystem` for
  `--amd64-rootfs`, and `check Dockerfile` for `--check`; `--quiet` does
  not silence them. A build it skips because the tag exists, and
  `--print-tag`, print none. Its stdout and exit status are as today.

### One format

- **R12:** `step::timed`, `step::run`, `step::print_slowest` and
  `run_timed` print byte for byte as today, and every line this task
  prints or logs is a time line, so one reader reads them all.

### Reading the log

- **R13:** `scripts/instance log` prints the step log of the line's
  checkout of the folder it runs in (a gate copy's or child worktree's is
  its checkout's or parent's) on stdout, `steps.log.1` then `steps.log`, as they
  are, and nothing when neither exists, with status 0. It creates, starts
  or replaces no container, builds nothing, runs no logged step and takes
  no hold. When the container is not running it prints `instance:
  <container> is not running; no step log to read` on stderr and exits 3;
  when its image has no step log, `instance: <container>'s image has no
  step log` on stderr and exits 3; when it belongs to another folder, two-instances R2's line and status.
- **R14:** `scripts/step-log [--run <id>] [<file>...]` reads time lines
  from each file in turn (`-` for stdin), or with no file from
  `scripts/instance log`, ignoring every other line, so a saved gate or
  audit output reads as well as the step log. It prints the four sections
  of Interfaces, leaving out an empty one. Acceptance: a saved gate output
  with a failed check, whose end line `step::run` ends with `:`, lists
  that check under `took` and not under `no end`.
- **R15:** A name is a step-log name only when its first field is `step`,
  `wait` or `build` and its second and third fields have the run id's and
  item id's shapes (Interfaces); any other name has no id. An end line
  ends the timed item it pairs with: for a step-log name, the start line
  with the same item id; for a name with no id, the earliest start line
  of the same name not yet paired. An end line with no start line, as
  when its start was rotated away, still counts in `took`, `command` and
  `waited`. Acceptance: `build-image.sh`'s `build
  softwareforliberty-solibre-os-dev-amd64:0123456789ab root filesystem`
  has no id, and pairs by name.
- **R16:** With `--run <id>`, only timed items of that run id count; time
  lines with no run id are left out.
- **R17:** An unknown option, or `--run` with no value, prints `usage:
  step-log [--run <id>] [<file>...]` on stderr and exits 2. When files
  can't be read, it prints `step-log: cannot read <file>` on stderr for
  the first of them and exits 1, having printed nothing on stdout. When `scripts/instance log` fails,
  `step-log` prints nothing on stdout and exits with its status.
- **R18:** Input with no time line prints nothing and exits 0.

### Documents

- **R19:** The README says where the step log is, its cap, what a long
  step prints on stderr, and how to read and summarise it;
  `docs/README.md` lists this spec; `GLOSSARY.md` gets the terms in
  Glossary additions; two-instances gets a change log row naming this
  task: R26's folders and its Interfaces' work volume folders gain
  `logs/`, and its Interfaces' `scripts/instance` has fifteen verbs and
  the new command `scripts/step-log`.

## Interfaces

**Time lines:** `<t>` is the host's local date and time, `date '+%F
%T'`; `<n>` whole seconds; any number of leading spaces:

```
[<t>] start: <name>
[<t>] ok: <name> (<n> s)
[<t>] ==> <name> failed (<n> s)
```

A failed end line may end in `:`, as `step::run` prints it before a
failed check's output; this task's own lines never do.

**Names in the step log**, fields separated by one space, the last running
to the end of the name:

| Timed item | Name |
| --- | --- |
| logged step | `step <run id> <item id> <kind> <command>` |
| hold wait | `wait <run id> <item id> <what> held by <script> pid <n>` |
| image build | `build <run id> <item id> <arguments>` |

- `<run id>`: digits, `.`, digits (Instance's `<pid>.<epoch>`).
- `<item id>`: digits, `-`, digits, held by no other timed item of the
  step log.
- `<kind>`: the step's kind (such as `make` or `mutation`), or `shared` for
  a command run in the shared instance outside a sandbox.
- `<command>`: the step's command words joined by single spaces, each tab,
  newline and carriage return a space; over 300 characters, its first 297
  and `...`. A shared call's is the caller's command.
- `<arguments>`: the call's arguments to `build-image.sh` joined by single
  spaces, or `-` with none.
- `<what>`, `<script>`, `<n>`: as in two-instances R16's line.

On stderr (R10) a long step's name is its `<command>` alone. Example:

```
[2026-12-05 10:00:00] start: step 4123.1764928800 1764928800-77 make make build
[2026-12-05 10:00:45] ok: step 4123.1764928800 1764928800-77 make make build (45 s)
```

**`scripts/instance log`:** R13; Instance's fifteenth verb, for scripts,
not a setting.

**`scripts/step-log [--run <id>] [<file>...]`**, stdout:

```
no end: [<t>] <name>
took: <n> s <name>
command: <count> x, <total> s, at most <max> s: <kind> <command>
waited: <count> x, <total> s: <what>
```

- `no end`: each timed item with a start line and no end line, oldest
  first.
- `took`: the ten slowest ended timed items, slowest first, with their
  names as their lines have them.
- `command`: the step log's ended logged steps grouped by kind and
  command, the ten with the most total seconds, most first.
- `waited`: ended hold waits grouped by `<what>`, most total seconds
  first.
- Ties in each section are ordered by name, in byte order.

Exit status: 0; 1 (R17); 2 (usage); `scripts/instance log`'s.

**Messages:** R13's `is not running` and `image has no step log` lines; R17's usage and `cannot read`
lines; R10's and R11's time lines on stderr. Nothing else changes where a
test matches it.

## Quality requirements

- **Q1:** A gate run with nothing changed, in a gate copy, takes at most 3%
  longer than on the commit before this task (median of three warm runs).
- **Q2:** `scripts/step-log` summarises a full step log (8 MiB) in at most
  10 seconds on the host.

## Constraints

- Built after fuzz-memory, on top of its change to the audit's fuzz step.
- Two-instances' infrastructure: one shared instance and one instance per
  checkout; Docker reached only through Instance (`scripts/instance`,
  `scripts/lib/instance/`); the work volume's fixed folders.
- `scripts/build-image.sh` and `step-sandbox` stay POSIX sh;
  `scripts/step-log` uses what the host scripts use today (Bash 4.4 or
  later, macOS's tools).
- The gate at every commit; the audit and `make run` at the end.

## Assumptions

- Unattended decision: the step log lives in the work volume, as the idea
  says. Not chosen: a file beside the hold records in the checkout's git
  folder, which would log waits and builds before the container runs and
  read without Docker, but is not where the user asked for it.
- Unattended decision: lines due while the line's checkout's container is
  not running are dropped (R4). Not chosen: keeping them on the host and
  writing them once it runs, or a host-side file for them.
- Unattended decision: the step log is rotated at 4 MiB with one previous
  part (R8), never emptied by a run. Not chosen: emptying it when a run
  starts, like the other fixed folders, which would wipe a concurrent
  run's lines and the history `step-log` summarises; a bigger cap.
- Unattended decision: a long step is one past 5 seconds (the idea's "a few
  seconds"), its stderr lines named by its command alone, and `--tty`
  steps print none, so `make shell` is never interrupted. Not chosen: 2 or
  10 seconds; the full log name on stderr.
- Unattended decision: a hold wait's end is logged but not printed on
  stderr, so two-instances R16's line and the tests that match it are unchanged. Not
  chosen: a `waited` line on stderr.
- Unattended decision: Q3-style measurements keep their method and don't
  read the step log, as the idea's open point asks; `step-log` can be used
  by hand. Not chosen: changing the measurement specs.
- Unattended decision: the summariser is a new command, `scripts/step-log`,
  as `scripts/run-times.sh` is a library POSIX scripts source, not a
  command. End lines carry no exit status, to keep `step::timed`'s
  format.
- A line that can't be written is dropped silently (R7), so a full disk
  never fails a step that would otherwise pass.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-05 | R15, Interfaces | Run ids and item ids have fixed shapes, and only names whose fields match them carry an id; acceptance with `build-image.sh`'s root filesystem line | spec-reviewer 1, spec round 1 |
| 2026-12-05 | R14, Interfaces | A failed end line may end in `:`, as `step::run` prints it; acceptance with a saved gate output's failed check | spec-reviewer 2, spec round 1 |
| 2026-12-05 | Definitions | A step run in the shared instance logs to the caller's checkout's step log; nothing goes to the store | spec-reviewer 3, spec round 1 |
| 2026-12-05 | R4 | The seed build's lines are almost never logged | spec-reviewer 4, spec round 1 |
| 2026-12-05 | R10 | A long step ended by a signal prints its failed end line on stderr; stderr lines print whether or not R4 logs them | spec-reviewer 5, spec round 1 |
| 2026-12-05 | R7, Interfaces | Stderr also changes by R11; Messages lists R10's and R11's lines | spec-reviewer 6, spec round 1 |
| 2026-12-05 | R13 | Reads the line's checkout's step log, a gate copy's or child's included | spec-reviewer 7, spec round 1 |
| 2026-12-05 | Definitions, R1, R6, R15, R16, Interfaces | Entry renamed Timed item, as the glossary's entry is the store's | spec-reviewer 8, spec round 1 |
| 2026-12-05 | Definitions, R11, Glossary additions | Time line added to the glossary additions; "root filesystem" as the glossary writes it | spec-reviewer 9, spec round 1 |
| 2026-12-05 | R17, Interfaces | Ties ordered by name; `command` and `waited` count only ended items; the first unreadable file is reported | spec-reviewer 10, spec round 1 |
| 2026-12-05 | R20 | Only the image's sandbox wrapper writes the step log in the container, taking lines as data | project-docs-reviewer 1, spec round 1 (two-instances R17, record 0007) |
| 2026-12-05 | Definitions | The shared instance's unsandboxed commands are logged as steps, as two-instances R17 calls them | project-docs-reviewer 2, spec round 1 |
| 2026-12-05 | R20 | The sandbox wrapper also reads the step log, for `scripts/instance log` (R13) | spec-reviewer 1, spec round 2 |
| 2026-12-05 | R6 | Host-written items end `failed` in subshells too; a checkout step's end line is its sandbox setup's, written when the step or its run ends, so a joined command's or SIGKILLed shell's step still gets one | architecture-reviewer 1 and 2, design round 1 |
| 2026-12-05 | R6, R10 | Ending a run writes no line itself, so a step whose setup alone was SIGKILLed keeps its start line alone; R10's stderr lines are the host's, its `failed` line printed when the starting shell is interrupted or dies, nothing for a later log end line | spec-reviewer 1 and 2, design round 2 |
| 2026-12-05 | R19 | The two-instances row also names its Interfaces' work volume folders gaining `logs/` | project-docs-reviewer 3, spec round 1 |
| 2026-12-06 | R8 | A logged step's end line is not checked against the cap, so a step costs no size check at its end | performance-reviewer 1, rebuild round 1 |
| 2026-12-06 | R10 | A shell killed by SIGKILL has its `failed` line printed once the step's `docker exec` ends too, as the timer's pipe is held by it | spec-reviewer 3, rebuild round 1 |
| 2026-12-06 | R7, R13 | A container that runs an image from before this task gets no log options: its steps run unlogged, and `log` says its image has no step log | spec-reviewer 2, architecture-reviewer 1, test-reviewer 1, rebuild round 1 |
| 2026-12-06 | R8, R13 | R13 and Messages give the exact `image has no step log` line; R8 no longer states a total bound, as several end lines may each pass the cap | spec-reviewer 1 and 2, rebuild round 2 |

## Glossary additions

To apply at build time, not now:

- **Time line:** a line `step::timed`, `step::run`, `run_timed` and the
  step log print: `[<date> <time>] start: <name>`, `ok: <name> (<n> s)`
  or `==> <name> failed (<n> s)`.
- **Step log:** a checkout instance's log of its steps, hold waits and
  image builds, one time line at each start and end, in its work volume's
  `logs/`, capped at two parts of 4 MiB.
- **Work volume** (changed): also holds the step log, in `logs/`, which no
  run empties.
