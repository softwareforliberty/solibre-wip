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
- **R2:** Before the second run the audit waits until the engine's
  one-minute load is under half its processors, checking every 15 s, for at
  most `QUIET_WAIT_SECONDS` (600 by default); past that it runs anyway.
  The load is the engine's, which every checkout's container shares.

Acceptance: a timed goal that fails both times fails the check with both
runs' lines and the load line; a quiet engine starts the second run at
once (2026-12-19, by a probe that sourced the audit).

## Out of scope

- Raising or lowering any target.
- Timed figures outside the audit, such as the smoke test's limits.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
