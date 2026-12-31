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
in order, abridged to the wait, retry and some figure lines (the runs lines
before each repeated figure are left out):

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
caret at the end is drawn by the worker, not the page click's ordering the
requirement first guessed.

**Cause, confirmed (diagnosis on `spike/steadier-caret`, 2026-12-31).** The
first reading of this section, that a stop landing before the app's
`set-field-text` leaves the end caret and that R13's settle covers it, was
wrong: with the settle in (b62d4949) 2 of 6 valid runs still showed the end
caret. The worker's log of 8 boots (5 end carets) showed the cause in
`WindowScene::ShownField`: a text set since the last frame moved the drawn
caret to the end, and the props' caret was put back only when it differed from
the caret the last frame took. In `demo typing` (`Hello`, Left, Left, `X`),
the second Left (caret 3) and the `X` (`HelXlo`, caret 4) sometimes commit
between the same two frames; the frame before took caret 4, so the props'
caret 4 equalled the last one, nothing put it back, and the drawing kept
caret 6. The picture is decided during the typing, which is why the settle
before the stop changed nothing; the stopped demo's field click then focused
the field and drew the stale caret. `FieldState`'s constructor had the same
fault (it drew at the text's end and recorded the props' caret as seen). The
fix is R22 (the spec's change log, 2026-12-31).

| Evidence | Before the fix | After |
| --- | --- | --- |
| Unit test `TestATextWithTheCaretTheFrameShowedKeepsThatCaret`, 5 runs | RED 5/5 | GREEN 5/5 |
| Boots, `scale2:demo frozen`, valid ones | 3 end carets in 9 | 0 in 16 |

The lines "textset n35 len 6 props caret 4 state caret 4" with no `select` after
it were in all 5 failing boots, and `select n35 caret 4` followed it in the 3
passing ones (logs in `.vibes/debug-steadier-caret/samples/`, which is not in
git).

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

## The other stops of an app (R14)

Judged on 2026-12-31 for the race R14 names, a message the app is sent just
before the stop whose effect a later check reads, and again for R12's
confirmed cause (a field's caret after a text set), which none of them reach:
none of the four draws a text field.

| Step | Verdict | Reason |
| --- | --- | --- |
| `step_editor_hung_typing` | not racy | The editor is sent nothing before the stop; the key goes to the stopped app, and the preceding step ends with a record or screen wait. The editor's text area has no `FieldState`, so R22's fault isn't there. |
| `step_sheet_hung` | not racy | The key (`4`, Enter) goes to the stopped app, after the pid read; the grid has no field drawing. |
| `step_settings_hung` | not racy | The click on the switch goes to the stopped app; the previous step ends with a screen compare. |
| `step_theme_to_stopped_app` | not racy | The stopped test client is sent nothing; the click is on the switch, and its screen compares follow. |

`step_hung_quit` stops through `smoke::demo_signal`, so it settles first (R13).

## `frozen-typed.png` (R15)

Kept as committed. It shows `HelX|lo`, the caret where the app has it, which
is the outcome R22's fix gives; the end-caret picture (`HelXlo|`) was the
race's outcome and is not the reference.

## `step_demo_frozen`, 20 runs in a row (R16)

On 2026-12-31 at 70d56388 (R22's fix in the image, `make build` first),
`SMOKE_UNTIL='scale2:demo frozen' scripts/on-audit/boot-smoke-test-qemu.sh`,
one boot each, looped from the host (`.vibes/steadier-speed-checks/r16/`, not
in git): 21 boots, 20 valid, all 20 passed `demo frozen` with the caret at 4,
none with the end caret. One boot (the 9th) failed earlier at `demo
animates`, the known separate flake
(`.vibes/ideas/smoke-demo-animates-flake.md`); it was rerun and not counted.
Before the fix at b62d4949: 2 of 6 valid runs showed the end caret (4 of 26
before the settle).

The whole smoke test, twice, at the same commit: the scale-2 boot passed
(273 s), the direct boot passed, and the scale-1 UEFI boot failed from
`device helper killed` on (11 rows fail after it), both times, in 3 s. The
traced run shows the step's own check `[[ "$(smoke::wfield Two 1)" !=
"${two_worker}" ]]` failing: `smoke::await_state Two ok` returns at once after
`kill -9` of Two's worker because the record still says `ok`, so Two's worker
pid is the old one. The audit of a461e987 passed this step in 5 s
(`.vibes/status-bar-timer-cancel/audit-final.log:316`). Not caused by R22's
caret change, which that step doesn't reach; whether the branch's earlier
core or record changes make the record update later was not found.

Cause (diagnosis-2): the record now carries the `<input>` count, so the click
in `helper_killed` writes it, and the record's 1 s write interval holds back
the write for the worker's death. Fixed in the smoke flow: `helper_killed` and
`step_worker_killed` wait with `smoke::await_restarted` (`ok` under a pid other
than the killed one). After the fix, `SMOKE_UNTIL='uefi:process helper
killed'` passed (122 s; `device helper killed` and `process helper killed`
both PASS), and the whole smoke test passed once (306 s; all boots, `worker
killed` 3 s, `device helper killed` 7 s). No known flake (`demo animates`,
worker-killed tick) showed, so no reruns.

By hand, `smoke::settle` against a stopped demo (the STOP sent before the
settle in a temporary edit, reverted): the step fails after 5 s with
`step_demo_frozen: Toolkit Demo did not settle within 5 s before its stop`.

## Q1: timed programs' wall times and wait lines

Before: `.vibes/status-bar-timer-cancel/audit-final.log` (the audit of
a461e987, lines 13237 to 13407 and 13796 to 13802).

| Program | Before: wall time | Before: wait line | Before: figures | After: wall time, wait line, figures |
| --- | --- | --- | --- | --- |
| `text area speed` | 13 s, run twice (6 s each) | none; failed at "an engine load of 2.54/10" | ASCII rope build 180.97 ms, then 94.84 ms on the retry (limit 100); prose first frame (native IsText) 25.47 ms, 26.06 ms | Audit of 72684c81, `audit.log` 06:28:29: 61 s with its build (31 s), the run itself 6 s; wait line "text-area-speed: engine 0% busy after 4 s; measuring"; ASCII rope build 17.52 ms (runs 40.20, 17.72, 17.62, 17.52, 17.61), prose first frame (native IsText) 19.06 ms, passed. Q8 re-runs (3, each 4 to 5 s through `scripts/instance step make`): ASCII rope build 16.78, 17.01, 17.17 ms; prose native first frame 18.00, 18.09, 18.18 ms; all exit 0 |
| `text app speed` | in the same audit | none | prose first frame after SetText 165.86 ms (limit 100, OVER); short lines 148.37 ms (OVER) | Audit of 72684c81: two tries of 5 s and 6 s, each with the wait line "engine 0% busy after 4 s", both failed: prose 117.52 and 116.67 ms, short lines 116.96 and 114.32 ms (limit 110, OVER). After Q8 (R23), 3 re-runs of 4 s: prose 60.12, 60.70, 61.19 ms; short lines 59.48, 60.10, 61.07 ms; all exit 0 |
| `sheet speed` | 7 s | none | passed | Audit of 72684c81: 15 s with its build (6 s); wait line "sheet-speed: engine 0% busy after 4 s; measuring"; open 1,000 x 26 numbers 4.43 ms, first frame from the first transaction 2.87 ms, passed. Q8 re-runs (3, 4 s each): open 4.05, 4.49, 4.33 ms; all exit 0 |

The Q8 re-runs are this task's, on one quiet machine minutes after the
"before" runs below; the rest is from the audit of 72684c81
(`.vibes/steadier-speed-checks/audit.log`, 05:42 to 06:30), which failed
only `text area speed`, at `text-app-speed`.

## Q8: `text-app-speed`'s first frame after SetText

From `.vibes/steadier-speed-checks/diagnosis-3/report.md` (the diagnosis:
no code regression; the Docker VM's memory is too fragmented for
transparent huge pages, so each timed first frame faults fresh pages in).

- One run of the program: 990,835 minor faults, 0 major. `thp_fault_alloc`
  rose by 13 and `thp_fault_fallback` by 1,886.
- `/proc/buddyinfo`, Normal zone: no free order-9 or order-10 block, with
  4.8 GB free; THP `always`, defrag `madvise`. `glibc.malloc.hugetlb=1`
  gave 104 ms.
- The first touch of 1 GiB of fresh memory takes 980 ms, a second touch 79
  ms: about 3.4 us per 4 KiB fault.
- With `GLIBC_TUNABLES=glibc.malloc.mmap_max=0:glibc.malloc.trim_threshold=68719476736`
  (diagnosis commit 8d732b85 on spike/steadier-settext), prose reads 61.9 to
  62.7 ms and short lines 61.3 to 61.5 ms, a spread under 1 ms, against
  102 to 106 ms without; at 243a8d97's `src/` the same two cases read 62.0
  and 61.2 ms with the pages kept, 102.9 and 102.6 ms without. So about 42
  ms of the figure is page faulting; text-area-speed is not affected.

Before and after the Makefile change (R23), on the same machine minutes
apart, `make -s _text-app-speed` through `scripts/instance step make`:

| Run | Prose first frame after SetText | Short lines |
| --- | --- | --- |
| Before, run 1 | 99.73 ms | 99.62 ms |
| Before, run 2 | 98.94 ms | 98.73 ms |
| After, run 1 | 60.12 ms | 59.48 ms |
| After, run 2 | 60.70 ms | 60.10 ms |
| After, run 3 | 61.19 ms | 61.07 ms |
