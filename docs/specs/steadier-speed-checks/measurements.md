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

## The frozen demo's caret (R12)

30 runs of `SMOKE_UNTIL='scale2:demo frozen' scripts/on-audit/boot-smoke-test-qemu.sh`
on 2026-12-31, one boot each, looped from the host. The demo and the
smoke script carried logging that is not committed: each app message the
toolkit handled (except the two most frequent kinds), each text-field press
with the editor's caret before and after, and the guest's uptime at each
SIGSTOP and SIGCONT, read back from the kernel log after the compare.

| Outcome | Runs | Count |
| --- | --- | --- |
| `frozen-typed` passes (`HelX\|lo`) | 22 | 22 |
| `frozen-typed` fails, caret at the end (`HelXlo\|`) | 12, 23, 26, 29 | 4 |
| failed earlier, at `demo animates` | 7, 8, 16, 22 | 4 |

Both outcomes appeared, in 26 runs that reached the step. The four
`demo animates` failures are a separate flake the loop met, left to a
follow-up (the user, 2026-12-31, Q7): they are not counted and not fixed.

**Cause.** The demo's log is the same in both outcomes. Between the second
SIGSTOP and the later SIGCONT it handles nothing, and the page was already
the Text page, so `smoke::demo_page` clicked nothing and slept nothing before
the stop. The click in the field and the keys are handled only after the
SIGCONT, with the app's own caret at 4 in every run (`press caret 4 -> 6`),
yet the stopped window's screen showed the caret at the end in four. So the
caret at the end is drawn by the worker: its focused-field drawing puts the
caret at the end of the text until the app's `set-field-text` moves it
(likely, from reading `window_scene.cc` about lines 1180 to 1210 and
`scene_tree.cc` about lines 1269 to 1272; no log shows it). A stop that lands
before that update leaves the picture. R13's settle covers it: the pong
travels behind the app's earlier messages on its connection, so the worker
has the caret update before it sends `settled`. The cause is the worker's, not
the page click's ordering the requirement first guessed; the spec was changed
(change log, 2026-12-31).

Log lines, run 12 (fails) and run 5 (passes), the demo's stderr in the guest's
kernel log (kernel time in microseconds) and the guest's uptime at each stop:

```text
run 12: STOP 61.99, CONT 69.04, STOP 71.45, CONT 82.47
  12,563,42379532  R12 press caret 0 -> 0     (the earlier `demo typing` step)
  12,596,82520724  R12 press caret 4 -> 6     (the field click, after the CONT)
run 5:  STOP 62.65, CONT 69.86, STOP 72.30, CONT 79.15
  12,564,42664152  R12 press caret 0 -> 0
  12,597,79201020  R12 press caret 4 -> 6
```

`frozen-typed.png` is the passing outcome (the app's caret at 4), so R15 keeps
it. The runs' logs and the failing images were kept in
`.vibes/steadier-speed-checks/r12/`, which is not in git.
