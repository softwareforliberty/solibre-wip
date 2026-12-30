# Spec: timed-checks

## Summary

The audit's timed checks, `text area speed` and `sheet speed`, fail when a
figure goes over its target. On 2026-12-19 files-app's audit failed `text
area speed` on the scalar first frame, which also failed on master: run by
hand at 12:09, the step ran beside another checkout's commit gate. Run on a
quiet engine at 12:24 the same figure was 93.71 ms against its 100 ms limit,
so another run's load is enough to push it over.

## Requirements

- **R1:** When a timed check's run fails, the audit runs it once more and
  the second run decides the check. The first run's lines stay in the
  results, followed by a line naming the goal and the engine's load at the
  end of the first run, as `<one-minute load>/<processors>`.
  Now: steadier-speed-checks R3, R4: each program is retried on its own,
  and the line gives the busy share.
- **R2:** Before the second run the audit waits until the engine's
  one-minute load is under half its processors, checking every 15 s, for at
  most `QUIET_WAIT_SECONDS` (600 by default); past that it runs anyway.
  The load is the engine's, which every checkout's container shares.
  Now: steadier-speed-checks R1 to R3: a quiet wait before the first run
  too, by busy from `/proc/stat`, for at most 120 s.

Acceptance: a timed goal that fails both times fails the check with both
runs' lines and the load line; a quiet engine starts the second run at
once (2026-12-19, by a probe that sourced the audit).
Now: steadier-speed-checks R2: a quiet engine starts each run after two
samples, about 4 s.

## Out of scope

- Raising or lowering any target.
  Now: steadier-speed-checks R9: the rope builds' target is
  `text-area-speed`'s own 100 ms, which no spec stated before.
- Timed figures outside the audit, such as the smoke test's limits.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-30 | R1, R2, Acceptance, Out of scope | `Now: steadier-speed-checks` lines: each program is retried on its own, the wait is by busy from `/proc/stat` and comes before the first run too, and the rope builds' target is `text-area-speed`'s own | steadier-speed-checks R11 |
