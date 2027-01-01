# Spec: steadier-speed-checks

## Summary

The audit's timed checks, `text area speed` and `sheet speed`, fail on noise
rather than on slow code, and each failure costs a whole audit, about two
hours. This task makes them steadier: each timed program waits for a quiet
engine before its first run, measured from `/proc/stat`; each single-sample
figure takes the minimum of five runs after a warm-up; every target gets 10%
headroom through one shared factor, while each target stays the number its
spec states; and each program gets its own wait and retry. It also makes
the smoke test's "demo frozen" step and two unit tests with tight real-time
limits deterministic. The brief, with the measured failures, is
`.vibes/ideas/steadier-speed-checks-vibe.md`. The audit's users are the
vibes runs and the user, who read its results.

## Scope

**In scope:**

- The quiet wait before each timed program's first run and before its retry
  (R1 to R4), which changes timed-checks R1 and R2.
- Repeated single-sample figures in the three timed programs (R5 to R8).
- The shared headroom factor and the figure lines (R9, R10).
- The earlier specs' `Now:` lines and `docs/README.md`'s Specs list (R11).
- The smoke test's frozen-demo end caret: diagnosis, the worker's fix and the
  smoke flow's waits (R12 to R16, R22).
- The settle round trip and the input count in display-core,
  display-worker, the worker protocol and the window record, for R13
  (R19 to R21).
- `test_helper_connection` and config's `test_engine` (R17, R18).

**Out of scope:**

- Raising or lowering any target: each spec's target stays as it states it.
- The smoke test's own timed limits (smoke-speed, smoke-until).
- Growth tests, which time a figure at two sizes and check the ratio: a
  follow-up idea once this task has run for a while.
- Any change to the heavy slot.
- The p95 figures' sampling, and the figures printed with no target, such
  as sheet-speed's "256 cells into a grid of 1,000".
- The watch-list tests the brief names (`test_helper_link.cc`,
  `test_device_client.cc`, `test_socket_platform.cc`, config's
  `test_service.cc`, `test_driver.cc`, service-kit's `test_clock.cc`).
- Any library or product code change for R17 and R18: only the two test
  files change.

## Definitions

See the glossary for **Engine**, **Timed check**, **Target** and **Failing
limit**.

- **Timed program:** one of the three native programs the timed checks run:
  `text-area-speed` and `text-app-speed` (check `text area speed`), and
  `sheet-speed` (check `sheet speed`).
  Now: canvas-slider Q1, Q2: `slider-speed` (check `slider speed`) and
  `image-pieces-speed` (check `image pieces speed`) are timed programs too,
  under R1, R3, R5 to R10 and R23.
  Now: controls-state-in-app-part-1 Q1, Q2: `controls-speed` (check `controls
  speed`) is a timed program too, under the same rules.
- **Busy:** the share of the engine's CPU time, over every processor, that
  was not idle between two reads of the aggregate `cpu` line of
  `/proc/stat` 2 s apart, read inside the checkout instance: 100 × (1 −
  (Δidle + Δiowait) ÷ Δtotal), where total sums the line's user, nice,
  system, idle, iowait, irq, softirq and steal fields. Printed as a whole
  percent, rounded down. One such pair of reads is a **sample**. The line
  counts every container's CPU use on all the engine's processors, a
  `--cpuset-cpus` limit included (source:
  research/proc-stat-in-container.md).
- **Quiet:** two samples in a row each under 15% busy.
- **Quiet wait:** taking samples one after another until the engine is
  quiet, for at most `QUIET_WAIT_SECONDS` (120 by default) but always at
  least one sample, then printing the wait line (Interfaces).
- **Single-sample figure:** a figure with a target that the program timed
  once per run before this task: in `text-area-speed`, the ASCII, CR LF and
  0xE2-heavy rope builds, and for prose and for short lines the first frame
  (native `IsText`); in `text-app-speed`, the first frame after `SetText`
  for prose and for short lines; in `sheet-speed`, the open of 1,000 x 26
  numbers, the first frame from the first transaction and the open at the
  range cells' limit. The scalar first frames are not single-sample
  figures: they are computed (R5).
- **Repeated timing:** a timing taken six times in one run of its program:
  one warm-up, never judged, then five runs, whose minimum is its value.
- **Repeated figure:** a single-sample figure taken as a repeated timing,
  whose warm-up and runs are printed (R7).
- **`IsText` timings:** for prose and for short lines, the scalar and the
  native `IsText` check of the text: repeated timings with no target, which
  print no figure line and no runs line.
- **Headroom factor:** 1.10, the one constant every timed program
  multiplies a target by to get its failing limit.

## Requirements

### Quiet engine

- **R1:** After `build_for_timing` and before each timed program's first
  run, the audit runs a quiet wait, then the run. Each of the three
  programs has its own wait: `text-app-speed`'s starts once
  `text-area-speed`'s deciding run (R3) has ended.
- **R2:** When `QUIET_WAIT_SECONDS` pass without a quiet engine, the wait
  line says so and the run starts anyway; a wait never fails a check by
  itself. When `/proc/stat` can't be read or its `cpu` line parsed, the
  wait line says the busy share is unknown and the run starts at once.
  Acceptance, by a probe that sources the audit, recorded in
  `measurements.md`: on a quiet engine the run starts after the first two
  samples, about 4 s; with a CPU-bound process on every processor it starts
  after `QUIET_WAIT_SECONDS`, with the timed-out wait line.

### Retry

- **R3:** When a timed program's run fails, the audit prints the retry line
  (Interfaces), with the busy share of one sample taken right after the
  failed run, runs a quiet wait, and runs the program once more; the second
  run decides that program. The first run's lines stay in the results.
  This replaces timed-checks R1's load line and the whole of timed-checks
  R2: the measure is busy from `/proc/stat`, not the one-minute load
  average, and the default wait is 120 s, not 600.
- **R4:** The check `text area speed` runs `text-area-speed` and then
  `text-app-speed`, each with R1 and R3, and runs `text-app-speed` whatever
  `text-area-speed`'s outcome. The check fails when either program's
  deciding run fails. `sheet speed` runs `sheet-speed` the same way.
  Acceptance: with `text-area-speed` made to fail both its runs,
  `text-app-speed` still gets its own wait, run and, if needed, retry.

### Repeated figures

- **R5:** Every single-sample figure is a repeated figure, and the `IsText`
  timings are repeated timings. Each scalar first frame is computed from the
  minima of its native first frame and of its two `IsText` timings, as it
  is computed today from their single values (native frame − native check +
  scalar check), and prints its figure line but no runs line.
- **R6:** Each of a repeated figure's six runs starts from the state the
  single run started from before this task: a new rig or session, with
  nothing of the text laid out, shaped or cached by an earlier run in the
  program, so all six time the same work. The p95 figures, and the first
  key and maximum `text-app-speed` prints beside each, are measured once
  per program run, as before.
- **R7:** Before each repeated figure's figure line, the program prints its
  runs line (Interfaces).
- **R8:** One helper in `speed_support.h` takes a repeated timing, and
  every repeated figure and `IsText` timing uses it. A native test the commit gate runs gives
  it a workload slow on its first run only, and expects the figure to be
  the fast value; the test fails when the warm-up is removed.
- **R23:** The three timed programs run with malloc keeping the pages it
  frees: the Makefile's goals `_text-area-speed`, `_text-app-speed` and
  `_sheet-speed` each set `GLIBC_TUNABLES` to
  `glibc.malloc.mmap_max=0:glibc.malloc.trim_threshold=68719476736`, from
  one shared variable. The warm-up (R5) is there so the timed runs measure
  the code; without this, glibc returns each large block to the kernel on
  free, and every timed run faults fresh pages in, a cost that measures the
  Docker VM's memory (fragmented, so no transparent huge pages) and not the
  code. The user's decision (Q8, below); the proof is in measurements.md.

### Headroom

- **R9:** A figure with a target fails only when its value is greater than
  its failing limit, target × the headroom factor; a value equal to the
  limit passes. The factor is one constant in `speed_support.h`, used by
  all three programs, and no program holds a limit of its own: each keeps
  its target as the number its spec states, under a name ending
  `TargetMs`, and the rope builds keep the program's own 100 ms
  (`kRopeBuildTargetMs`, before this task `kRopeBuildLimitMs`), which no
  spec states and R11 records in timed-checks. The limits are in
  [Failing limits](#failing-limits).
- **R10:** Each figure line prints the target and the failing limit
  (Interfaces), ending ` OVER` when the figure fails, and ` over target`
  when it is over its target but not over its limit.

### Earlier specs

- **R11:** timed-checks R1 gains a line "Now: steadier-speed-checks R3,
  R4: each program is retried on its own, and the line gives the busy
  share", and R2 "Now: steadier-speed-checks R1 to R3: a quiet wait before
  the first run too, by busy from `/proc/stat`, for at most 120 s". Its
  Acceptance paragraph gains "Now: steadier-speed-checks R2: a quiet engine
  starts each run after two samples, about 4 s", and its Out of scope a
  line "Now: steadier-speed-checks R9: the rope builds' target is
  `text-area-speed`'s own 100 ms, which no spec stated before".
  text-editor Q3, file-tracking Q5 and spreadsheet Q3, whose "a higher one
  fails" now means higher than the failing limit, each gain "Now:
  steadier-speed-checks R5, R9, R10: a single-sample figure is the minimum
  of five runs after a warm-up, and a figure fails only above its target ×
  1.10." Each of the four specs gains a change log row naming this task.
  timed-checks' "Out of scope: raising or lowering any target" stays.
  `docs/README.md`'s Specs list gains steadier-speed-checks.

### The frozen demo in the smoke test

`step_demo_frozen` (`scripts/on-audit/boot-smoke/display-screendumps.sh`)
shows the demo's Text page, sends the demo SIGSTOP, clicks near the end of
its text field, types `a b c`, waits for not-responding and compares the
screen with `tests/smoke/references/frozen-typed.png`, which shows the
caret unmoved, "HelX|lo". On 2026-12-30 (a461e987, scale 2) it showed the
caret at the end, "HelXlo|", and the same code passed earlier that day.

- **R12:** Before the smoke flow changes, the cause is confirmed: a loop
  runs the step's Text-page part at scale 2, by hand or as a cut-down smoke
  flow, logging when the demo handles each message of the page switch
  (with where its field's caret is) and when SIGSTOP lands, until both
  outcomes have appeared or 30 runs have passed. `measurements.md` records
  the runs, the count of each outcome, the cause named and the log lines
  that show it. Logging added to the demo for this is not committed. The
  cause the 30 runs found (2026-12-31, measurements.md): the demo handled
  the same messages in both outcomes and no click before its stop. The
  diagnosis on `spike/steadier-caret` then proved the cause: it is the
  worker's, in `WindowScene::ShownField`. A text set since the last frame
  moved the drawn caret to the end, and the props' caret was put back only
  when it differed from the caret the last frame took, so `demo typing`'s
  Left, Left and `X` (the last two landing between the same two frames)
  left the caret at the end of `HelXlo` while the app's was at 4; the
  stopped demo's field click then focused the field and drew that caret.
  The settle before the stop doesn't change that, since the caret was
  decided during the typing. Acceptance: both outcomes reproduced, the cause
  named, and R22's tests, which fail before the fix and pass after it. The
  cause named is neither the click-and-sleep ordering the first draft of this
  requirement guessed (research/qmp-input-ordering.md still holds for R13's
  input wait) nor a race at the SIGSTOP.
- **R13:** Before each SIGSTOP the smoke flow sends to the demo (the three
  in `step_demo_frozen` and the one in `step_hung_quit`,
  `desktop-rows.sh`), the flow waits until the demo has handled every
  message sent to it before, in two waits:
  1. **Input:** before the input that precedes the stop (such as
     `smoke::demo_page`'s click), the flow settles (as in 2) and notes the
     window's `<input>` count (R20) from the record line that shows the
     `<settled>` rise, which display-core wrote after reading every input
     waiting at the request (when that settle hasn't come within
     `DEMO_SECONDS`, the step fails with `<step>: <title> did not settle
     within <DEMO_SECONDS> s before its input`); after the input, it waits
     until the record
     shows the count risen by at least the counted events it sent (R20),
     in place of the fixed sleep. When it hasn't within `DEMO_SECONDS`, the
     step fails with `<step>: <title> did not get its input within
     <DEMO_SECONDS> s before its stop`.
  2. **Settle (R19):** the flow notes the window's `<settled>` count, sends
     the settle request, and waits until the record shows a higher count.
     When it hasn't within `DEMO_SECONDS`, the step fails with `<step>:
     <title> did not settle within <DEMO_SECONDS> s before its stop`.

  A drawn frame or a fixed sleep doesn't count for either. Input sent
  before the first settle and still unread by display-core when it was
  handled would count toward the rise; each step before a stop ends with a
  screen compare or a record wait after its last input, and R16's runs are
  the check. The settle stays before each stop (the user, 2026-12-31), as the
  message-ordering guarantee R14 and the stops need; it isn't what clears the
  end caret, which R22 does.
- **R14:** The other stops of an app in the smoke flow
  (`step_editor_hung_typing`, `step_sheet_hung`, `step_settings_hung` in
  `desktop-rows.sh`, and `step_theme_to_stopped_app` in `window-steps.sh`)
  are each judged for the same race: a message the app is sent just
  before the stop whose effect a later check reads. Each that has it gets
  R13's wait; `measurements.md` lists each with its verdict and reason.
  `step_worker_stuck` stops a worker, not an app, and is left as it is.
- **R15:** `frozen-typed.png` shows the field as the demo had it when it
  was stopped, which file-tracking R46 keeps unchanged by the click and
  keys. It stays as committed unless R12 shows the committed image is the
  outcome the race gives; then it is retaken from the fixed flow, and
  `measurements.md` says why.
- **R16:** After R13 to R15, `step_demo_frozen` passes 20 runs in a row at
  scale 2, recorded in `measurements.md`, and the audit's smoke test
  passes. If any run shows the caret-at-end outcome, the run stops and
  reports. R22's worker fix is part of the code these runs test. The record
  is written at most once a second and now also changes on counted input, so
  a smoke wait for a worker's restart (`step_worker_killed`,
  `helper_killed`) waits for the window to be `ok` under a pid other than
  the killed one (`smoke::await_restarted`), never for `ok` and then one
  pid check, which a stale read passes or fails at once.
- **R22:** The worker draws the caret and selection the app put in the
  field's props (ADR 0039, file-tracking R39): whenever the field's text was
  set since the last frame, whether or not they differ from those the last
  frame took, and on the field's first drawing, which starts at the props'
  caret and selection and not at the end of the text. A `set-field` that
  changes the text still puts the caret at the end, since the scene tree sets
  the props' caret there. Acceptance: `TestATextWithTheCaretTheFrameShowedKeepsThatCaret`
  and `TestAFieldSetBeforeItsFocusShowsTheToolkitsCaret` in
  `test_window_scene`, red before the fix.

### Settle

A settle is a round trip from the smoke flow to every app with a window,
behind everything already sent to it, like Wayland's `wl_display.sync` and
X11's `XSync` (the user, 2026-12-30).

- **R19:** The settle, end to end:
  - **Core:** when display-core receives SIGUSR1 (the settle request, sent
    by the flow from the guest shell), it first reads every input event
    waiting for it and handles it as usual, then sends one `settle`
    (Interfaces) to each worker that has a pid and at least one window,
    behind every message it has sent that worker. A `settle` the worker's
    connection can't take at once is dropped, as scene-workers R6 drops
    any core message, so that settle is never answered and R13's wait
    fails. SIGUSR1 is otherwise unused by display-core.
  - **Worker:** on `settle`, the worker sends its app a **settle ping**:
    the app protocol's `ping`, with the next serial of the one sequence
    every ping the worker sends takes, behind every message it has sent
    the app. A full app connection keeps up to 16 settle pings, in order,
    each sent only after every message kept before it, unlike the watch's
    due ping, which still goes first. The worker holds at most 16 settle
    pings in all, sent or kept: a settle past that sends no ping and is
    **covered** by the newest one held, which then stands for every settle
    it covers (a ping sent for one covers one). Its pong sends `settled`
    once for each settle the ping covers, so every settle the core counts
    is answered exactly once and the counts never drift; the covered
    settle's answer comes with the newest ping's, so it vouches only for
    the messages sent before that ping, a limit that holds only while the
    app has 16 settle pings unanswered. A pong whose serial is the watch's outstanding ping's
    answers that ping (toolkit-demo R48); one whose serial is the oldest
    settle ping's answers it, and the worker sends display-core `settled`;
    any other pong is a protocol error, as today. Settle pings are never
    the watch's ping: they neither make a ping due nor start or end the
    not-responding watch. The app and toolkit don't change: they answer
    every ping, in order, already (toolkit-demo R53). When the worker takes
    the handshake of a restarted core, each settle ping it holds belongs to
    the old core: the app's pong of it is still matched in order, but the
    worker sends no `settled` for the old core's settles, since the new core
    counts none outstanding for them. A held ping covers only the settles of
    the core now connected, so when the new core's settle is covered by a
    ping held from the old one (16 held across the restart), that ping's
    pong sends `settled` for it, and the counts stay in step.
  - **Count:** a `settled` raises `<settled>` (R20) by one on every window
    the worker had when the core sent the oldest `settle` outstanding to
    it; a `settled` with no `settle` outstanding to that worker is a
    protocol error (scene-workers R35, Limits). A stopped app never
    answers, so its counts stay until it is continued, when each settle
    ping it holds is answered in turn. A worker that ends with settles
    unanswered answers none of them.
  - **Input first:** the settle covers only input display-core has read:
    QMP's return orders nothing in the guest, so the flow first waits on
    the input count (R13, R20; source: research/qmp-input-ordering.md).

  Acceptance, by native tests the commit gate runs: the core sends one
  `settle` to each worker with a window, only after the messages sent
  before the request and the input events waiting at it; on a full app
  connection the worker sends its settle pings after the messages kept
  before them and holds 16 settle pings, covering a 17th by the newest; it
  sends `settled` only on a settle ping's pong, once for each settle the
  ping covers, the watch's not-responding state is unchanged by a
  settle ping, and a pong of neither kind is a protocol error; a
  `settled` raises the count of each of a two-window worker's windows by
  one; and an unexpected `settled` is a protocol error.
- **R21:** `worker` becomes version 12, risen in place, its other messages
  staying as they are. These gain Now: lines naming steadier-speed-checks
  R19, each with a change log row naming this task: scene-workers R6 (a
  full app connection keeps up to 16 settle pings in order), Interfaces
  and messages ("`worker` version 12: `settle` from core and `settled`
  from worker, with no fields") and Limits (a `settled`: a `settle`
  outstanding to that worker); toolkit-demo R48 and its Limits `pong` row
  (a pong may also answer the oldest settle ping). The display's
  `docs/reference.md` gains a paragraph saying what version 12 adds, and
  `docs/architecture/gui.md`'s Protocol line gives the `worker` interface
  at version 12 (Now: steadier-speed-checks R19, R21).
- **R20:** The window record (scene-workers' Window record) gains two
  columns after `<state>`, before the title: `<input>`, the counted events
  display-core has sent the window's worker since the window was made, and
  `<settled>`, the settles the window's app has answered since then, each
  from 0. A **counted event** is a pointer button press or release, or a
  key press, repeat or release, display-core sends the worker, the key
  repeats display-core makes itself included; motion, wheel, `enter` and
  `leave` are not counted, nor anything display-core keeps for itself,
  such as a shortcut it handles.
  A rise of either is a change the record is rewritten for within 1
  second. Acceptance, by native tests the commit gate runs: a press and
  release on a window raise its `<input>` by 2, a key press and release by
  2, a motion by 0, and input to one window leaves another's count as it
  was. Every reader of `core/windows` in the repository reads the new
  columns: the smoke flow's `WINDOW_COLUMNS` and `WINDOW_LINE`
  (`window-steps.sh`) among them. The scene-workers spec's Window record
  gains "Now: steadier-speed-checks R19, R20: the `<input>` and
  `<settled>` columns", with a change log row naming this task,
  and the display's docs (`src/services/org.solibre.display/docs/`) that
  describe `core/windows` or the worker protocol say the same.

### Unit tests with real-time limits

- **R17:** `TestAFullListenQueueIsAFailedTryAtOnce`
  (`src/services/org.solibre.display/tests/display-core/sys/test_helper_connection.cc`)
  expects the try to fail with `EAGAIN`, `clock.Sleeps() == 0`, the fake
  clock's time still 9950, and the real time of `ConnectAtStart` under 1 s,
  in place of 100 ms, as a guard against a connect that blocks in the
  kernel. Proved red, not committed: a sleep through the clock in
  `ConnectAtStart`'s failure path makes the test fail.
- **R18:** `TestOpenReturnsAfterASecondWithNoAnswerAndTheValuesComeLater`
  (`src/services/org.solibre.config/tests/sys/test_engine.cc`) keeps its
  lower bound, Open waiting more than 900 ms, and drops the 1600 ms upper
  bound. In its place, when Open returns, `Synced()` is false and `Get().a`
  is still 1, and the values arrive later, as the test already checks
  through `DispatchUntil`. Proved red, not committed: the fake peer
  replying within 100 ms of the open makes the new check fail.

## Interfaces

### Audit result lines

`<program>` is `text-area-speed`, `text-app-speed` or `sheet-speed`, and
`<n>` a whole percent.

- Wait line, quiet: `<program>: engine <n>% busy after <s> s; measuring`.
- Wait line, timed out: `<program>: engine still <n>% busy after <s> s;
  measuring anyway`.
- Wait line, unreadable: `<program>: engine busy unknown; measuring`.
- Retry line: `<program> failed with the engine <n>% busy; run again once
  it is quiet` (or `busy unknown` in place of `<n>% busy`).

`<s>` is the whole seconds the wait took, and in the timed-out line `<n>`
is the last sample's busy share. `QUIET_WAIT_SECONDS` stays the setting's
name; unset, empty or anything but a whole number of seconds (digits only)
means 120. With 0 the wait takes its one sample, so it prints the
timed-out line (R2) after about 2 s.

### Program lines

- Figure line: `<program>: <what> <value> ms (target <t> ms, limit <l>
  ms)` then ` OVER`, ` over target` or nothing (R10), each number with two
  decimals. `<what>` is the figure's name as printed today, such as
  `prose first frame (native IsText)` or `open 1,000 x 26 numbers`.
- Runs line (R7): `<program>: <what> warm-up <w> ms, runs <r1>, <r2>, <r3>,
  <r4>, <r5> ms`.

The line `IsText of the text: scalar X ms, native Y ms` prints the two
`IsText` timings' minima. Every other line the programs print stays as it
is. A program exits 1 when
a figure fails and 2 when a measurement went wrong, as today.

### Settle (R19, R20)

- Request: SIGUSR1 to display-core; the flow sends it as `kill -USR1
  $(pidof_ display-core)` through `step_line`.
- `protocol/worker.kdl` rises to version 12 in place (R21) and gains two
  messages with no fields, at ids unused in it: `settle`, from core, and
  `settled`, from worker.
- Window record line: `<worker pid> <window id> <x> <y> <width> <height>
  <focused> <state> <input> <settled> <title>`, `<input>` and `<settled>`
  whole numbers.

### Failing limits

| Target (ms) | Limit (ms) | Figures |
| --- | --- | --- |
| 100 | 110.00 | first frames, rope builds, sheet opens, commit to frame |
| 33.0 | 36.30 | area keys, scroll and selection frames |
| 16.7 | 18.37 | field keys |
| 1.0 | 1.10 | apply and toolkit's handling |
| 20 | 22.00 | chain and direct recalculation |
| 50 | 55.00 | ranges recalculation |
| 200 | 220.00 | open at the range cells' limit |

## Quality requirements

- **Q1:** `measurements.md` records each timed program's wall time and the
  wait lines in one audit before and one after this task, and the
  single-sample figures' values in both. The after audit's `text area
  speed` passes in one run with no retry on a quiet engine (the brief's
  acceptance for the cold first run of "first frame after SetText").
- **Q2:** Every new or changed file passes its guide's linters, under
  clang-tidy 23's checks, designated initializers included.
- **Q3:** The audit's harnesses cover version 12 of `worker`, with
  `settle` and `settled` included.

## Constraints

- C++23 under the gate's checks (languages/C++, build/Make); Bash under
  languages/BASH. American spelling.
- Code it touches: `scripts/on-audit/audit.bash` (`text_area_speed`,
  `sheet_speed`, `timed_run`, `engine_load`, `wait_for_quiet`); the
  `Makefile`'s speed goals only as needed for R4 and R8;
  `src/services/org.solibre.display/tests/speed/` (the three programs and
  `speed_support.h`); the smoke flow's `display-screendumps.sh`,
  `desktop-rows.sh`, `window-steps.sh` and possibly `frozen-typed.png`;
  the two test files of R17 and R18; the four specs of R11 and
  `docs/README.md`; and for R19 to R21 display-core (its signal
  handling, input counting, worker messages and window record),
  display-worker (its handling of `settle`, its ping serials and pong
  matching, and its app outbox), `protocol/worker.kdl`, the audit's
  harnesses for `worker`, every reader of `core/windows`,
  `docs/specs/scene-workers/spec.md`, `docs/specs/toolkit-demo/spec.md`
  and the display's docs. No app, toolkit or app protocol change.
- The waits and samples run inside the checkout instance, as
  `wait_for_quiet` does today, through `read_only`.

## Assumptions

- The retry stays (R3): the brief left it to the designer, recommending
  it. With R1 and R5 a failure is more likely real, and a second run costs
  minutes against an audit's two hours. Not chosen: dropping it.
- The 15%, 2 s and 120 s the brief gave as "about" are taken as stated.
  At most a timed-out wait before each of the three programs' first runs
  and retries: 12 minutes of an audit on an engine that never quiets.
  Other sessions' load alone had the engine 71% busy during the research
  (source: research/proc-stat-in-container.md), so on busy days the wait
  will often reach its 120 s cap, and the repeated figures (R5) absorb the
  rest. Not chosen: a higher threshold, which would let another session's
  compile count as quiet.
- iowait counts as idle in busy, since a process waiting on a disk leaves
  the CPU free; steal counts as busy, since it is CPU time the engine's
  host took.
- R17 keeps a real-time guard rather than checking the socket is
  non-blocking, because a failed try leaves no socket to check: the
  connection's `Fd()` is -1 after it (`test_helper_connection.cc:256`).
- The checks keep their names, `text area speed` and `sheet speed`, so
  the audit's results read as before.

## Open questions

None open. One decided:

- **Q8 (decided by the user, 2026-12-31): how `text-app-speed`'s first frame
  after SetText stops reading 100 to 117 ms.** The cause is page faults on
  memory glibc gave back, in a Docker VM too fragmented for huge pages
  (measurements.md, Q8), not a code regression. Chosen: (a) set malloc's
  tunables in all three speed goals, so every program measures the same way
  (R23). Not chosen: (b) keep the faults in the figure and print the change
  in `thp_fault_fallback` beside each run, so a slow figure carries its
  cause; (c) restart or compact the Docker VM before the timed checks, which
  is outside the project.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-30 | R13 | The input wait notes `<input>` from the record line of a settle made first, and the closing note follows. | architecture-reviewer 1 (design-1): a count read from a stale record line could let the wait pass before the click was read. |
| 2026-12-30 | R9 | Targets are named `…TargetMs`; the rope builds' is `kRopeBuildTargetMs`. | architecture-reviewer 3, project-docs-reviewer 1 (design-1): the glossary keeps "limit" for the failing limit. |
| 2026-12-30 | R13 | Step 1's settle has its own failure line, `… did not settle … before its input`. | spec-reviewer 1 (spec-4): step 2's line wouldn't say which settle failed. |
| 2026-12-30 | R21 | gui.md's Protocol line gives `worker` version 12. | project-docs-reviewer 2 (design-1): the architecture page names the interface's version. |
| 2026-12-30 | R17 | The fake time the test starts at is 9950, not 9900. | Building R17: at 9900 the start has 100 ms left, so one fake pause of 100 ms comes before the give-up and `Sleeps()` is 1; at 9950 (as `TestALinkThatStartsLate...` has it) the first failed try gives up with no pause. |
| 2026-12-31 | R12 | The cause is the worker's end-of-text caret before the app's `set-field-text` arrives, not a click before the stop; R13's settle still covers it. | steadier-speed-checks batch 9, R12 diagnosis (30 runs, 4 caret-at-end): the demo handled the same messages in both outcomes and no click before its stop. |
| 2026-12-31 | R16 | 20 runs in a row, not 10, and a caret-at-end run stops the work. | User 2026-12-31 (Q6): the fix's cause is likely, not confirmed. |
| 2026-12-31 | R12, R13 | The cause is `ShownField`'s caret, set while typing, not a race at the stop; the settle stays before each stop but doesn't clear the end caret. | spike/steadier-caret diagnosis: worker log of 8 boots (5 end carets) and a unit test red 5/5, green after the fix; the settle at b62d4949 left 2 end carets in 6 valid runs. |
| 2026-12-31 | R16 | A smoke wait for a worker's restart waits for `ok` under a new pid (`smoke::await_restarted`), not `ok` then one pid check. | Whole smoke failed 2/2 at `device helper killed`: the record carries the input count, so the click writes it and the 1 s write interval holds back the kill's write (diagnosis-2). |
| 2026-12-31 | R22 | New: the worker takes the app's caret and selection whenever the text was set since the last frame and on a field's first drawing. | The same diagnosis; ADR 0039 makes the caret the app's. |
| 2026-12-31 | R19, R21 | The worker holds at most 16 settle pings, sent or kept; a settle past that is covered by the newest one, whose pong sends one `settled` for each settle it covers. This replaces "a 17th is dropped and never answered". | architecture-reviewer 1 (a dropped settle left the core's answer numbers one behind for good) and security-reviewer 1 (the held pings grew with the app's silence), rebuild-1; the user's coordinator accepted both. |
| 2026-12-31 | R19 | A held old-core ping carries the new core's covered settles: a restart sets each held ping's covered count to 0, and a pong sends `settled` for the settles then covered, none for a count of 0. | bug-reviewer 1 and spec-reviewer 1 (rebuild-2): a new settle covered by an old-core ping was answered by no `settled`, so the core's counts drifted. |
| 2026-12-31 | R19 | A settle ping held when the core restarts is answered by its pong in order, but sends no `settled`. | bug-reviewer 1 (rebuild-1): a `settled` for the old core's settle reached a new core with none outstanding, a protocol error that killed the worker. |
| 2026-12-31 | R23 | New: the three timed programs run with malloc keeping its freed pages (`GLIBC_TUNABLES`, one Makefile variable). Q8 recorded as the user's decision. | User 2026-12-31 (Q8, option a); diagnosis-3: the first frame after SetText read 100 to 117 ms because of first-touch page faults, 62 ms with the pages kept. |
| 2026-12-31 | Definitions | A `Now: canvas-slider Q1, Q2` line: two more timed programs, `slider-speed` and `image-pieces-speed` | canvas-slider R33, rebuild-4 project-docs-reviewer 1 |
| 2027-01-01 | Definitions | A `Now: controls-state-in-app-part-1 Q1, Q2` line: one more timed program, `controls-speed` | controls-state-in-app-part-1 R23 |
