# Measurements: steadier-speed-checks

## The quiet wait (R2)

Run by `scripts/by-hand/probe-quiet-wait.bash`, which sources the audit and
runs `quiet_wait text-area-speed` in the checkout's instance, on 2026-12-30.

| Engine | `QUIET_WAIT_SECONDS` | Wait line | Time |
| --- | --- | --- | --- |
| quiet (no gate or audit running) | 120 | `text-area-speed: engine 0% busy after 4 s; measuring` | 5 s |
| a CPU-bound `sh` loop on each of the 10 processors | 10 | `text-area-speed: engine still 100% busy after 10 s; measuring anyway` | 16 s |
| another run's tests busy at the start | 40 | `text-area-speed: engine still 12% busy after 40 s; measuring anyway` | 47 s |

The quiet run starts after the first two samples, about 4 s. The loaded run
starts after `QUIET_WAIT_SECONDS` with the timed-out line. The third row is
what a busy engine does: samples near 15% alternate and never make two in a
row. The "time" column adds the instance step's start, about 1 s.

## Each program's own wait, run and retry (R4)

The audit's `text_area_speed`, run from a script that sources the audit, with
`kRopeBuildTargetMs` lowered by hand to 0.001 (not committed) so
`text-area-speed` fails both its runs. The lines it appended to the results,
in order:

```text
text-area-speed: engine 0% busy after 4 s; measuring
text-area-speed: ASCII rope build 17.55 ms (target 0.00 ms, limit 0.00 ms) OVER
  (and the CR LF and 0xE2-heavy rope builds, also OVER)
text-area-speed failed with the engine 0% busy; run again once it is quiet
text-area-speed: engine 0% busy after 4 s; measuring
text-area-speed: ASCII rope build 17.37 ms (target 0.00 ms, limit 0.00 ms) OVER
  (and the other two)
text-app-speed: engine 0% busy after 4 s; measuring
text-app-speed: prose first frame after SetText 106.51 ms (target 100.00 ms, limit 110.00 ms) over target
text-app-speed: short lines first frame after SetText 106.28 ms (target 100.00 ms, limit 110.00 ms) over target
```

`text_area_speed` returned 1, for text-area-speed's deciding run.
`text-app-speed` got its own wait line and its run after both failures. It
passed (its lines are over target, not over the limit), so it needed no
retry.
