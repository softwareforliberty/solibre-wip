# Design: steadier-speed-checks

## Kind of software

- **OS components** (the OS components guide): display-core and the scene
  worker gain the settle and the input count (R19 to R21). Each keeps its
  pure core and its system edge, and display-core reads the settle request
  in its event loop, never in a signal handler.
- **Build, test and audit tooling,** for which the architecture page alone
  applies: the audit's timed checks (Bash), the three timed programs and
  their shared header (C++), the Makefile's speed goals, and the smoke flow
  (Bash).

`<DS>` is `src/services/org.solibre.display`; `<SM>` is
`scripts/on-audit/boot-smoke`.

## Approach

**The quiet wait is one step inside the instance.** A new script,
`scripts/lib/engine-busy.bash`, holds the busy formula and the wait loop
in one place. The audit runs it through `read_only`, once for each wait
and once for each retry's sample, and turns what it prints into the
Interfaces lines. Not chosen: one step for each sample, which adds a
step's start-up to every 2 s sample. Not chosen either: keeping the logic
in `sh -c` strings in `audit.bash`, where ShellCheck can't see the loop
and the formula.

**Each timed program has its own make goal.** `_text-area-speed` runs only
`text-area-speed`, and a new `_text-app-speed` runs `text-app-speed`. The
audit runs, waits for and retries each on its own (R1, R3, R4). Not
chosen: `make -k` over the joint goal, which still gives one status for
two programs.

**One helper times a repeated figure, and the caller does the timing.**
`speed::Repeat` calls a function six times, and each call returns the
milliseconds its own timed work took. Each caller builds its new rig or
session inside that function, outside its timed span (R6). Only
text-app-speed's session can time a first frame after `SetText`, because
the span ends inside its loop, so a helper that ran its own clock around
the function couldn't serve it. **One reporter judges every figure**
(`speed::ReportFigure`): the three programs' own `Report`s go, so the
headroom factor, the verdict and the figure line each live in one place
(R9, R10).

**The settle and the input count** follow
[0044](../../adr/0044-the-smoke-flow-settles-apps-with-a-round-trip-before-it-stops-one.md).
display-core keeps the settle's bookkeeping in constant memory, as
`docs/architecture/gui.md`'s Bounded core asks. Each worker has a count
of settles sent and a count answered, and each window keeps the
sent-count from when it was made. A `settled` answers settle number
`answered + 1`, and raises every window made before that settle was sent.
Not chosen: a list of window ids for each outstanding settle, which grows
with every request a stopped app leaves unanswered.

**Settle pings share the outbox's one queue.** Each takes a place of its
own kind in `AppOutbox`'s queue, so it goes only after everything kept
before it. The watch's due ping still jumps ahead, as today. Not chosen:
a second queue, which would need its own rules to keep the order.

**display-core reads SIGUSR1 through its own signalfd,** in its system
layer. Not chosen: adding signals to service-kit's `EventLoop`, which
handles SIGTERM alone and is shared with config and pinned-places.

## Components

### Engine busy probe (`scripts/lib/engine-busy.bash`)

- **Job:** run inside the instance and print the busy share (Definitions).
  Its header follows the scripts layout (Task, When, How, Used by, Usage).
  It sources `lib/script-log.sh` and calls `script_log_start "$@"`, so its
  log lines go to stderr and its result line is alone on stdout. A usage
  error goes through `script_fail "<why>" 2`.
- **Depends on:** `/proc/stat` alone.
- **Interface:** `engine-busy.bash sample` prints `<n>` or `unknown`.
  `engine-busy.bash wait <seconds>` takes samples until the engine is quiet
  or the seconds pass, always taking at least one, and prints `quiet <n>
  <s>`, `timed-out <n> <s>`, or `unknown` on the first sample it can't
  take. It exits 0 for each of these.
- **Entry points:** the script's command line.

### Audit timed checks (`scripts/on-audit/audit.bash`)

- **Job:** R1 to R4. `text_area_speed` builds both programs once, then
  calls `timed_run text-area-speed _text-area-speed` and `timed_run
  text-app-speed _text-app-speed`. Both always run, and it fails when
  either fails. `sheet_speed` does the same for one program. `timed_run
  <program> <goal>` calls `quiet_wait`, runs the goal through
  `at_start_priority`, and on a failure prints the retry line, calls
  `quiet_wait` and runs the goal again. `quiet_wait <program>` reads
  `QUIET_WAIT_SECONDS` (anything but digits means 120), runs the probe's
  `wait`, and appends the wait line to `RESULTS`. `engine_load` and the old
  `wait_for_quiet` go.
- **Depends on:** Instance (`read_only`, `at_start_priority`) and the
  probe.
- **Entry points:** `check 'text area speed' text_area_speed` and `check
  'sheet speed' sheet_speed`, as today.

### Speed goals and the speed-support test (`Makefile`)

- **Job:** the goals above, each depending on its own program's key, as
  `_sheet-speed` does now. A test kind, `display-speed` (`CXX_TESTS` set to
  `<DS>/tests/speed`, with no layers), builds `test_speed_support.cc` into
  the gate's test programs (R8). The test kind's `test_*.cc` pattern
  leaves the `*_speed.cc` programs out.
  Each of the three run goals runs its program under `$(SPEED_ENV)`, one
  variable holding `GLIBC_TUNABLES` so malloc keeps its freed pages
  (R23).
- **Entry points:** `_text-area-speed`, `_text-app-speed`, `_sheet-speed`
  and the `_*-build` goals.

### Speed support (`<DS>/tests/speed/speed_support.h`)

- **Job:** what the three programs share. To today's helpers it adds:
  - `kHeadroom = 1.10` and `kRuns = 5`;
  - `struct RepeatedTiming { double warm_up_ms; std::array<double, kRuns>
    runs_ms; double Value() const; }`, where `Value()` is the minimum of the
    runs;
  - `RepeatedTiming Repeat(const std::function<double()> &run)`, which
    calls `run` once as the warm-up and then `kRuns` times;
  - `constexpr double FailingLimit(double target_ms)`;
  - `bool ReportFigure(std::string_view program, std::string_view what,
    double value_ms, double target_ms)`, which prints the figure line and
    is true when the figure fails;
  - `void ReportRuns(std::string_view program, std::string_view what, const
    RepeatedTiming &)`, which prints the runs line.
- **Depends on:** the standard library.
- **Entry points:** the header.

### Timed programs (`<DS>/tests/speed/*_speed.cc`)

- **Job:** R5 to R7, R9 and R10. Each keeps its targets as its own
  constants, renamed from `k…LimitMs` to `k…TargetMs` (such as
  `kFirstFrameTargetMs` and `kRopeBuildTargetMs`), and passes them to
  `ReportFigure`.
  - **text-area-speed:** each rope build is a `Repeat` over `FromBytes` of
    one text built once. For each text, the two `IsText` checks are
    `Repeat`s, and the native first frame is a `Repeat` that makes a new
    `Rig` in each call. The scalar first frame is computed from the three
    `Value()`s. The keys and applies run on one more `Rig`, whose first
    frame is shown untimed.
  - **text-app-speed:** `MeasureArea` becomes a `Repeat` of a session that
    only sets the text and times the first frame, then one more session
    that sets the text untimed and times the keys as today.
  - **sheet-speed:** includes `speed_support.h` and drops its copies of
    `Milliseconds` and `P95`. It keeps its own `Check`, whose message names
    the program. Each CSV is built once and opened inside the `Repeat`. The
    first frame's sets come from one untimed open, and each call makes a new
    `Rig` and delivers them.
- **Depends on:** speed support and the code each program times today.
- **Entry points:** the three programs' command lines.

### Settle request (`<DS>/display-core/sys/settle_signal.{h,cc}`, new)

- **Job:** SIGUSR1 as an event-loop descriptor.
- **Interface:** `std::expected<void, int> BlockSettleRequests()`, called by
  `main` right after `BlockTermination`. `static std::expected<SettleSignal,
  int> SettleSignal::Open()`, a signalfd that holds a `kit::UniqueFd`.
  `int Fd() const`, and `void Drain()`, which takes every pending request
  off the queue. Two requests that arrive before a read are one settle.
- **Entry points:** `sys/settle_signal.h`.

### Display core (`<DS>/display-core/`)

- **Job:** R19 core and count, and R20.
  - `display.cc`: `RunOn` opens `SettleSignal`, and `Core` watches its
    descriptor. `Core::OnSettleRequest` drains it, reads every input event
    waiting (`input_.Read()`), and passes them to
    `model_.OnSettleRequest(events, Now())`, then `Apply`. The glue only
    reads and passes, so the order is the model's and is tested there.
  - `core/display_model`: `OnSettleRequest(std::span<const InputEvent>,
    Millis)` handles the events as `OnInput` does, then sends
    `worker::Settle` to each worker with a pid and a window in the stack.
    A send the connection takes counts as sent (`WorkerState::SettleSent`),
    and one it can't take is dropped. Every counted event goes out through
    one private `SendInput(const Window &, message)`, from `OnRouted` and
    `RepeatKey`. Beside it, `IsCountedEvent(const WorkerInput &)` says which
    events count (R20). `SendInput` raises the window's input count when
    the connection takes the event.
    `Dispatch` takes `worker::Settled`. A count that rises calls
    `MarkRecord()`, whose existing 1 s write interval gives R20's "within
    1 second".
  - `core/workers.h`: `WorkerState` gains `SettleSent()`, the
    `settled`-with-no-settle check in `Check`, and `std::vector<std::uint32_t>
    OnSettled()`, the ids of the windows the worker held when that settle was
    sent. Each `Open` window keeps the sent-count from when it was made.
  - `core/windows.h`: `Window` gains `std::uint64_t input_count` and
    `settled_count`, both from 0.
  - `core/window_record`: `Text` writes the two counts it is given, after
    `<state>`.
- **Depends on:** as today, plus the settle request in `display.cc` and
  `main.cc`.
- **Entry points:** as today: `display.h` for `main`, and each layer's
  headers by name within its build layers.

### Scene worker core (`<DS>/display-worker/core/`)

- **Job:** R19 worker, and R22.
  - R22, `window_scene.{h,cc}`, `field_drawing.{h,cc}`: `ShownField`
    takes the props' caret and anchor (`drawing.Select`) whenever the text
    was set since the last frame or they differ from the last frame's, and
    `FieldState`'s constructor starts the drawing at the props' caret and
    anchor. `FieldDrawing::TextSet`, which moved the caret to the end, goes.
  - `ping.h`: `PingWatch` gains `std::uint32_t TakeSerial()`, the next
    serial of its one sequence, for a ping that isn't the watch's, and
    `bool Awaits(std::uint32_t serial) const`. Its header comment says it
    owns the worker's one ping serial sequence, which settle pings share.
  - `settle_pings.h` (new, pure): `SettlePings`, the settle pings that are
    outstanding, oldest first, at most 16 (`kMaxSettlePings`). Each entry
    holds the serial, whether the connection took it and how many settles
    of the core now connected it covers (`Orphan()` sets every count to 0
    when the core restarts; a pong at 0 is an orphan's). `bool Full()`,
    `Add(serial, bool taken)` (one settle covered), `Cover()` (one more
    settle on the newest entry), `Taken(serial)`, `Orphan()`,
    `Answer(serial)` (the ping removed, and what it was: none, an orphan,
    or a settle with its covered count, when the serial is the oldest's and
    the connection took it) and `Clear()`.
  - `app_outbox.h`: `enum class SettleSend { kSent, kKept, kDropped }
    SendSettlePing(std::uint32_t serial)`. It keeps up to 16 settle pings in
    the queue, each as an entry of its own kind; the worker holds no more
    than 16 settle pings in all, so the outbox's own drop of a 17th is never
    reached while the app is joined. It never
    sets `TakeGave`. `OnWritable()` returns `std::vector<std::uint32_t>`,
    the serials of every ping the connection took, in order.
  - `worker.cc`: `OnReady` takes `worker::Settle` (`OnSettle`). A pong goes
    to the watch when `pings_.Awaits(serial)`. Otherwise one that
    `settles_.Answer(serial)` takes sends `worker::Settled` to the core once
    for each settle the ping covers (none for an orphan, a ping of a core
    that has since restarted), and any other pong is the watch's protocol error, as today. When the app is
    gone, `settles_.Clear()` runs and no settle is sent.
- **Depends on:** as today.
- **Entry points:** `worker.h` for the worker's sys layer, as today.

### Worker protocol (`<DS>/protocol/worker.kdl`)

- **Job:** R21: version 12 in place, `settle` id 54 from core, `settled` id
  55 from worker, both with no fields. `tests/protocol/test_codecs.cc` round
  trips both, and `make _update-fuzz-seeds` rewrites the `worker` corpora
  from it (Q3).

### Smoke flow (`<SM>/`)

- **Job:** R13 to R16 and R20's readers.
  - `window-steps.sh`: `WINDOW_COLUMNS=10` and `WINDOW_LINE` read the two
    columns, and `smoke::wfield` documents 9 (input) and 10 (settled).
    `smoke::await_count <title> <column> <least> <seconds>` polls the
    record and prints, on stdout, the record line that met the wait.
    `smoke::settle <title> <before>` notes `<settled>`, sends `kill -USR1
    $(pidof_ display-core)` through `step_line`, waits for a higher count
    with `smoke::await_count`, and prints that line on stdout. On a timeout
    it prints `… did not settle … before its <before>` (`input` or `stop`)
    on stderr and fails. `smoke::await_input <title> <noted> <sent>` waits
    for `<input>` to reach at least `noted + sent`. `smoke::step_name` is
    the first `step_` function in `FUNCNAME`, for the failure lines.
  - `display-screendumps.sh`: `smoke::demo_page` runs `line="$(smoke::settle
    "Toolkit Demo" input)"` and takes the noted `<input>` from field 9 of
    that line, never from a new read of the record (R13 step 1). It clicks,
    and calls `smoke::await_input … 2` in place of its `sleep`. `smoke::demo_signal STOP` calls `smoke::settle "Toolkit
    Demo" stop` first. `step_idle_core`'s `read` takes the two new fields.
  - `desktop-rows.sh`: `step_hung_quit` stops the demo through
    `smoke::demo_signal STOP`, then prints the pid as it does now. Each R14
    stop that measurements.md finds racy gets `smoke::settle` the same way.
- **Depends on:** the window record and `step_line`.

### Unit tests with real-time limits

- **Job:** R17 and R18, in their two test files only.

### Specs and docs

- **Job:** R11's lines in timed-checks, text-editor, file-tracking and
  spreadsheet, and `docs/README.md`'s Specs list, with 0044 in its
  decision-record index. R20's and R21's Now lines go in scene-workers and
  toolkit-demo, and `docs/architecture/gui.md`'s Protocol line gives
  `worker` version 12 (R21). `<DS>/docs/reference.md` gets the
  version 12 paragraph and the record's columns, and `how-to.md`'s
  `core/windows` gets the columns.

## Boundary types

- **Audit to probe:** the probe's command line in, one line out. The audit
  turns that line into the wait or retry line, and nothing else parses it.
- **Program to reporter:** milliseconds as `double`, and a target in
  milliseconds. The reporter alone makes a target a failing limit.
- **Flow to core:** SIGUSR1, then the record's `<input>` and `<settled>`
  columns as whole numbers.
- **Core and worker:** `worker::Settle` and `worker::Settled`, decoded by
  the generated codec. **Worker and app:** the app protocol's `ping` and
  `pong`, unchanged.

## Flows

- **A timed check (R1 to R4):** `build_for_timing`, then for each program:
  `quiet_wait` → run. On a failure: `engine-busy.bash sample` → retry line
  → `quiet_wait` → run, and the second run decides.
- **A repeated figure (R5 to R10):** `Repeat(make the rig or session, time
  the work)` → `ReportRuns` → `ReportFigure(Value(), target)`. The scalar
  first frames and the `IsText` line come from the `Value()`s.
- **A stop in the smoke flow (R13, R19, R20):** the flow settles and notes
  `<input>` from the line that shows the `<settled>` rise, sends the input,
  and waits for the rise. Then it settles again: it notes `<settled>` and
  sends SIGUSR1. `Core::OnSettleRequest` drains the descriptor and gives
  the model the waiting input, which handles it and sends `settle`. The worker takes a serial,
  sends the settle ping or keeps it behind what it has kept, and adds it to
  `SettlePings`. The app answers with a pong, and the worker sends
  `settled`. The model raises `<settled>` on each window from `OnSettled`,
  and the record is written within 1 s. The flow sees the higher count and
  sends SIGSTOP.

## State and concurrency

- display-core and each worker run on one thread, through their event
  loops. SIGUSR1 is blocked from `main` on and read only through the
  signalfd, so it never interrupts code.
- `DisplayModel` alone changes the window counts, through `stack_`.
  `WorkerState` owns the settle counters. `SettlePings` and `PingWatch` are
  the worker's and own their state. The one serial sequence is
  `PingWatch`'s.
- The core's settle state is two counters for each worker and one number
  for each window, so a stopped app's unanswered settles cost nothing more.
  The worker keeps a serial for each outstanding settle ping, at most 16
  (`kMaxSettlePings`); a settle past that raises the newest entry's covered
  count, so the memory is bounded whatever the app does.
- Each repeated figure's rig or session ends before the next is made, so
  a program's peak memory stays that of one run, as before.

## Errors

- **Probe:** `unknown` for a `/proc/stat` it can't read or parse. The audit
  treats a failed step the same way. Neither ever fails a check (R2).
- **Programs:** exit 1 for a figure over its limit and 2 for a measurement
  that went wrong, as today.
- **display-core:** a signalfd it can't make ends the core with today's
  `FatalMessage("event loop", …)`. A `settled` with no settle outstanding
  goes through `OnProtocolError`, as other worker problems do.
- **Worker:** a pong of neither kind is a `Problem`, as today.
- **Smoke flow:** the two R13 lines, then the step fails.

## Dependencies

None new.

## Testing

- **Native, in the gate:** `test_speed_support` (R8: a function that
  returns 50 then 10 to 14 gives a warm-up of 50, the five runs and a
  value of 10, and was called six times; R9: a value equal to its limit
  passes, one just above it fails, and one between target and limit
  prints ` over target`); `test_window_record`; `test_workers`;
  `test_display_model` (R19's core and count acceptance, the input events
  given with the request handled before any `settle` goes out included,
  and R20's input acceptance); `test_ping`; `test_app_outbox`; `test_worker`;
  `test_codecs`; a display-core sys test that raises SIGUSR1 with it
  blocked and sees `SettleSignal`'s descriptor ready, then drained.
- **By probe and by hand:** R2's probe, which sources the audit; R4's run
  with `text-area-speed` made to fail; R12's loop, using the smoke test's
  until-row runs at scale 2 with logging in the demo that stays
  uncommitted; R16's 20 runs; R17 and R18's red proofs; and Q1's two
  audits. Each is recorded in `measurements.md` in the spec's folder.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Audit timed checks, Engine busy probe |
| R2 | Engine busy probe, Audit timed checks |
| R3 | Audit timed checks, Engine busy probe |
| R4 | Audit timed checks, Speed goals |
| R5 | Timed programs, Speed support |
| R6 | Timed programs |
| R7 | Speed support, Timed programs |
| R8 | Speed support, Speed goals (test kind) |
| R9 | Speed support, Timed programs |
| R10 | Speed support |
| R11 | Specs and docs |
| R12 | Smoke flow (by hand) |
| R13 | Smoke flow, Display core, Scene worker core |
| R14 | Smoke flow |
| R15 | Smoke flow |
| R16 | Smoke flow |
| R17 | Unit tests with real-time limits |
| R18 | Unit tests with real-time limits |
| R19 | Settle request, Display core, Scene worker core, Worker protocol |
| R20 | Display core, Smoke flow, Specs and docs |
| R21 | Worker protocol, Specs and docs |
| R22 | Scene worker core |
| Q1 | Audit timed checks, Timed programs |
| Q2 | every component |
| Q3 | Worker protocol |

## Boundary rules

The task adds no rule. The existing ones cover it:

- The build's `CXX_LAYERS` compile `display-core/core` and
  `display-worker/core` with only their own layers, so neither can include
  its sys layer. `settle_pings.h` and the window record's changes stay
  pure, and `settle_signal.h` is in `display-core/sys`.
- `display-escape` and `worker-escape` keep each one's includes in its own
  folder.
- `core-no-menus` is untouched, and no breach is added.
- Outside each component, code and the component's tests use only its
  entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | Scene worker core, State and concurrency | R19: `SettlePings` holds at most 16 entries, each with a covered count and an orphan flag; a settle past 16 is covered by the newest; a pong sends one `settled` per covered settle. | architecture-reviewer 1, security-reviewer 1 (rebuild-1). |
| 2026-12-31 | Scene worker core | R22: `ShownField` and `FieldState` take the props' caret; `TextSet` goes. | spike/steadier-caret diagnosis of the end caret. |
