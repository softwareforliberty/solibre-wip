# Spec: steady the smoke test's "demo animates" and "worker killed" steps

## Summary

Two steps of the boot smoke test (`scripts/on-audit/boot-smoke-test-qemu.sh`)
fail now and then with nothing wrong in the system: `demo animates`, in 7 of
25 boots on master d5d433e9, and `worker killed`, seen once. Each fails
because the step measures the wrong thing, not because of the system
under test. The audit runs these steps, and so does whoever runs the
smoke test by hand. Their checks still catch the faults they are for.

## Scope

**In scope:**

- How `demo animates` waits before its screendumps.
- How `worker killed` times the kill against the core's kernel log entry.
- The rows that own both steps in the toolkit-demo and scene-workers specs.

**Out of scope:**

- Every other smoke step, including the `sleep "${MOVE_SETTLE}"` after
  `demo animates`' expand click, and the boot-log rows that failed in 4 of 44
  of the diagnosis's boots (`root listing at boot`, `devices mount`,
  `mount table`).
- The worker's scroll indicator, its timings and the theme's `motion.fade`.
- The timed speed checks and growth tests.
- The display protocol and the window record.

## Definitions

- **Settle:** as the glossary defines it (ADR 0044), through `smoke::settle`.
- **Outside-box match:** two screendumps whose pixels all agree within the
  smoke's compare tolerance (16 per channel), except in the boxes named.
- **Scroll indicator:** toolkit-demo R40's indicator, its 4-unit thumb, which
  the worker shows while a scroll or list node moves and for 800 ms after, then
  fades out over `motion.fade` (200 ms). The page's scroll after the
  `Progress bar` click (160 ms) leaves it on screen about 1160 ms from the
  scroll's start. Source: `.vibes/smoke-flakes/diagnosis-animates/report.md`.

## Requirements

### demo animates

- **R1:** Before it clicks the Controls row's `Progress bar` child row, the
  step waits for a settle, as `smoke::demo_page` does before its click. After
  that click, it waits for the window record's input count to show the click's
  press and release (`smoke::await_input`), then for a second settle. Between
  the `Progress bar` click and the first screendump it does not `sleep`, and
  `DEMO_SCROLL_SETTLE` is removed. Each wait fails with the helper's own
  failure line (steadier-speed-checks R13, R14) worded for an input, not a
  stop: `<step>: <title> did not settle within <DEMO_SECONDS> s before its
  input`, and `<step>: <title> did not get its input within <DEMO_SECONDS> s
  before its input check`. `smoke::await_input` gains an ending argument, as
  `smoke::settle` has, defaulting to today's `before its stop`, so the other
  callers' lines stay as they are.
- **R2:** The step then takes screendumps 250 ms apart until three in a row
  are each an outside-box match with the next, leaving out the
  `controls-progress` box. Those three become the step's first, second and
  third dumps. The scroll indicator stands still for its 800 ms hold before
  it fades, so two matching dumps do not show it gone; three do. When no
  three dumps in a row match within `DEMO_SECONDS` (5 s) of the second
  settle, the step fails with `<step>: the screen did not settle outside the
  progress box within <DEMO_SECONDS> s (scroll indicator, R40)`. A compare
  that fails (not a mismatch) ends the step at once with the comparer's own
  failure line, not that one.
- **R3:** The step's checks are as before. The three dumps must not all match
  in the `controls-progress` box, and all three must be an outside-box match
  leaving out only `controls-progress`.
- **R4:** The toolkit-demo spec's Smoke test row `demo animates` says what R1
  to R3 send and pass, and drops "and `digits`" and its caret note: the step
  runs on the Controls page, where no digits field is shown. It gets a change
  log row.

### worker killed

- **R5:** Just before it sends `kill -9` to `One`'s worker, the step writes a
  mark to the guest's kernel log, in smoke-speed R10's form
  `<7>smoke: mark <t>` with `<t>` the guest's `$EPOCHREALTIME`, so its text
  matches no row's needle. It does not read the guest's uptime for this step,
  and `KILL_LOG_TICKS` is removed.
- **R6:** The kernel log check passes when the log holds
  `display-core: worker <pid> ended: killed by signal 9`, with `One`'s old
  worker pid, stamped no earlier than the mark and at most 2 seconds after it
  (`KILL_LOG_MICROSECONDS`, 2000000), by the two entries' kernel log
  timestamps. The scan stays a found scan, as smoke-speed R9 says: it reads
  from the start, takes the mark's stamp, and ends at the core's entry. The
  row's other checks (`killed-click`, the restored worker, the core's pid) are
  unchanged.
- **R7:** When the mark is not in the kernel log, the step fails with
  `<step>: the kill's mark is not in the kernel log`. When the core's entry is
  missing, the step fails as it does today. When the entry is earlier than the
  mark or more than 2 seconds after it, the step fails with
  `<step>: the core's entry at <logged> us is not within 0 to 2000000 us of
  the mark at <marked> us`.
- **R8:** The scene-workers spec's Smoke test row `worker killed` says what
  R5 to R7 send and pass. It gets a change log row and the assumption below on
  the two clocks.

## Interfaces

None. No option, record column or message changes. `DEMO_SCROLL_SETTLE`, an
environment override of the smoke test, is removed.

## Quality requirements

- **Q1:** `demo animates` passes 30 boots in a row of
  `SMOKE_UNTIL='scale2:demo frozen'` on the branch's head.
- **Q2:** `worker killed` passes 30 boots in a row of
  `SMOKE_UNTIL='uefi:worker killed'` on the branch's head.
- **Q3:** The audit's smoke test passes. A failure of an out-of-scope row that
  the base fails too goes to `already-on-base.md` with both runs' results.

## Constraints

- Bash in `scripts/on-audit/boot-smoke/display-screendumps.sh`
  (`step_demo_animates` and its constants) and
  `scripts/on-audit/boot-smoke/window-steps.sh` (`step_worker_killed`). A
  small mark-writing helper beside `smoke::kmsg_absent` in
  `scan-kernel-log.sh` may be shared by both. The specs are
  `docs/specs/toolkit-demo/spec.md` and `docs/specs/scene-workers/spec.md`.
- Use the smoke's existing helpers (`smoke::settle`, `smoke::await_input`,
  `qmp::screendump`, the compare tool, `smoke::kmsg_find`). Add no new `sleep`
  beyond R2's 250 ms gap between dumps.
- Keep to ADR 0039 and ADR 0044. Never modify `vendor/`.
- No harness drives a smoke step below a real boot, so the proof is a loop of
  boots (`bin/repro --runs 30 --timeout 300`).

## Assumptions

- The toolkit-demo row is brought to the code, not the reverse: the step runs
  on the Controls page, the boxes are page-prefixed in
  `tests/smoke/references/demo-boxes.txt`, and no digits field is shown there.
  The diagnosis found no caret or other animation in the differing pixels.
- A kernel log timestamp (`local_clock`) and the guest's uptime
  (`CLOCK_BOOTTIME`) differ by a constant set once each boot at
  `sched_clock: Marking stable`. It measured -17.3 to +50.0 ms over 13 boots on
  2026-12-31, with no drift by 65 s, so no row compares one with the other.
  Two kernel log entries in causal order never came out of order: the smallest
  gap measured was 115 us, over 400 cross-CPU pairs in each boot. A mark
  written by a fresh `echo` is never rate-limited: 0 of 5,200 went missing.
  Sources: research/kmsg-vs-uptime-clocks.md and
  `.vibes/smoke-flakes/diagnosis-tick/report.md`.
- The lower bound is the mark itself, with no tick of slack. Both stamps come
  from one clock, and the core's entry follows the mark causally (mark, kill,
  `SIGCHLD`, the core's write).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | R2 | The step waits for three dumps in a row that match outside the box, not two, and a failed compare ends it at once | review round 1 (the indicator holds still 800 ms before it fades) |
