# Spec: smoke-speed

## Summary

The audit's `smoke test` check, `scripts/smoke-test.sh`, boots the built
OS three times under emulated QEMU and took 319, 325 and 326 s in the
last three audits (UEFI boot about 170 s, scale-2 boot 144 to 151 s,
direct boot 3 s; `.vibes/ideas/smoke-test-analysis.md`). Most of that is
fixed waiting, not the OS: a `docker exec`, a step sandbox and a Python
start for each of about 100 to 150 screen comparisons, 11-second rests
before the rows that kill the core or a helper, one-second idle reads of
the kernel log, and fixed sleeps where a poll would do.

This task removes that waiting without removing or weakening any row:
the user's "no check cut" (desktop Q5) stands. Comparisons go to one
long-lived image comparer, the config rows fill the rests, and the
guest's fixed waits become waits that end when their event comes. The
audit keeps each row's time in its log. Whoever runs the audit or
`make smoke-test` gets the result: vibes' finish audit and developers.

## Scope

**In scope:**

- `scripts/smoke-test.sh` and its sourced parts (`smoke-display.sh`,
  `smoke-windows.sh`, `smoke-desktop.sh`, `smoke-config.sh`), and new
  sourced parts the design adds.
- `tools/imagecmp` and its pytest tests.
- `scripts/audit`'s `smoke test` check; `scripts/check` and
  `scripts/check-lines.sh` for the design's boundary rules, with their
  breaches.
- The `Now:` lines and change log rows R15 gives earlier specs, and
  `GLOSSARY.md`'s new term, Image comparer.

**Out of scope:**

- Removing, merging or loosening any row, whole-log check or limit,
  among them the three `root listing` rows, the six `config` rows and
  `idle core`: each is the user's call (desktop Q5).
- QEMU's options (`-smp`, an accelerator), merging or sharing boots, and
  running the check beside other audit checks (gate-speed-3 R21, R22).
- Waits that are part of what a row measures or sends: `frame time`'s
  pacing, `idle core`'s and `config service`'s CPU windows, `keyboard
  hotplug`'s 3 s and 1 s, `job control`'s 1 s, and the product's own
  timers (not-responding marks, freeze ends, fallback).
- The guest loops that already look every 0.5 s for a new pid, and the
  window record's waits (`smoke::await_state`, `await_field`,
  `await_title`).
- The OS itself: nothing under `src/` or `vendor/` changes.

## Definitions

- **Boot 1, boot 2:** the UEFI boot at 1280 × 800 and scale 1, and the
  one at 2560 × 1600 and scale 2 (display-core R43).
- **Row:** one labelled step of a boot, with its `  PASS`/`  FAIL` line
  (filesystem-hierarchy R36) and its `  time  <label>  <n> s` line
  (desktop's Smoke test).
- **Rest rule:** as seat-helper-split's Definitions.
- **Comparison:** one run of the image tool's `compare` or `encode` on
  a screendump or reference: a screen match poll, a steady-screen check,
  `demo animates`' compares, or the encode that keeps a failed row's
  screendump (display-core R44).
- **Image comparer:** as the glossary. **Comparer failure:** the
  comparer gives no reply line within 60 s of a request, or its output
  ends.
- **Kernel log scan:** a guest shell line that reads `/virtual/devices/kmsg`
  from its start. A **found scan** looks for an entry; an **absence scan**
  checks no entry matches. Today each ends only after 1 s with no new
  entry.
- **Apps-record wait:** `smoke::await_apps` or `smoke::await_no_apps`:
  waiting until a line of `core/apps` matches, or none does.

## Requirements

### Rows

- **R1:** Every row of every boot runs, with the label and the pass
  condition it has before this task, and every whole-log and direct-boot
  check stays as it is. Only the order R2 gives, the comparisons' route
  and poll (R4 to R7) and the waits R9 to R13 change. Acceptance: the labels of a full run's `PASS` lines, sorted, are
  those of a run of the base commit, sorted.
- **R2:** Boot 1 runs its rows from `forced close` on in this order:
  `forced close`, `windows return`, `config service`, `config fresh
  defaults`, `config survives restart`, `device helper killed`, `process
  helper killed`, `window close`, `display restarts`, `config heals`,
  `config hand edit`, `config migrates`, `seat restarts`, `display falls
  back`, `root listing after display`, `powers off`. Every other row of
  boot 1, and all of boot 2's, keep their order. `SMOKE_UNTIL`
  (smoke-until) stops after the row it names in this order.
- **R3:** The rest rule still holds: `windows return`, `device helper
  killed`, `process helper killed`, `display restarts` and `seat restarts`
  each start no sooner than 11 s after the running core and helpers
  started, and `display falls back` doesn't wait.

### Image comparer

- **R4:** Every comparison of a run goes to the image comparer. The smoke
  test talks to at most one comparer at a time; a comparer it ended after
  a comparer failure (R7) may run on in the instance until the run ends,
  which ends it. The first starts when the run's first
  UEFI boot starts; a comparer ends when the run ends, whether it passes,
  fails or is interrupted. No other compare step runs.
- **R5:** Each comparison's result is the exit status `python -m
  tools.imagecmp` gives for the same words. A reference file whose size
  or modification time changed since the comparer last read it is read
  again, so `UPDATE_REFERENCES=1` runs compare against what they wrote.
- **R6:** A screen match polls with at most 0.25 s between a comparison's
  reply and the next `screendump`, in place of `SMOKE_POLL`'s 0.5 s. Its
  time limit and every other poll are unchanged.
- **R7:** On a comparer failure the comparison fails, so its row fails
  as on a mismatch, and a row that expects a mismatch (`demo animates`'
  progress bar) fails too: the failure has its own status, 3, which only
  a mismatch (1) satisfies; the smoke test prints `smoke test: image comparer:
  no reply within 60 s` or `smoke test: image comparer: ended` to
  standard error, ends that comparer, and starts a new one at the next
  comparison.
- **R8:** `python -m tools.imagecmp serve` is the comparer's program, as
  [Interfaces](#interfaces) says.

### Guest waits

- **R9:** A found scan ends at the first entry it finds, and otherwise as
  today, 1 s after the last entry it read. The found scans are those of
  `display identities` (the keymap message), `worker killed`, `seat
  restarts`, `device helper killed` and `process helper killed` (init's
  signal line) and `config heals` (the `invalid value` line, which today
  reads for a fixed 2 s). Each row's pass condition is unchanged.
- **R10:** An absence scan first writes a mark entry of its own to the
  kernel log, at level 7, then reads up to that entry and ends there:
  the entries it checks are those logged before it started. When it
  reads no mark within 5 s, its row fails. The absence scans are the
  `display-core: lost` check of the two helper rows, `window close`'s
  `test-client:` check, and `editor quit`'s and `files quit`'s failure
  line checks.
- **R11:** Each wait for a pid to be gone (`worker stuck`, `app killed`,
  `forced close`, `window close`, `demo killed`, `hung quit`) looks every
  0.2 s and passes as soon as no process has the pid, within the 1 s it
  allows today; it fails when the pid is still there 1 s after the wait
  started.
- **R12:** `orphans reaped` looks for `/virtual/processes/<p>` every
  0.2 s for up to 3 s after it records `p`, printing `reaped` as soon as
  it is gone and `not reaped` if it is still there at 3 s.
- **R13:** An apps-record wait sends one shell line that reads `core/apps`
  in the guest every 0.25 s until the wait's condition holds or its
  seconds run out, then prints the record, in place of a line sent every
  poll (2 s for a launch row, 0.5 s otherwise). Its condition, its
  seconds and a launch row's 20-second limit are unchanged.

### The audit's log

- **R14:** The audit's `smoke test` check's result lines, whether it
  passes or fails, are the run's `  time` lines, `boot <name>: <n> s`
  lines, `smoke test: <n> s` line and any near-limit line, in the order
  `smoke-test.sh` prints them. A failed check still prints the script's
  whole output, as today.

### Earlier specs

- **R15:** config-service R61 gains `Now: smoke-speed R2.`; console-shell's
  `orphans reaped` row gains `Now: smoke-speed R12.` and its config rows'
  row (which places them after `display falls back`) `Now: smoke-speed
  R2.`; display-core R44
  and two-instances R36 gain `Now: smoke-speed R4.`; the Smoke test
  introductions of display-core, scene-workers and seat-helper-split gain
  `Now: smoke-speed R2.` (config rows run between their kill rows). Each
  such spec gains a change log row naming this requirement, and
  `docs/README.md` lists `smoke-speed` among its specs.
- **R16:** The audit's smoke step skips the smoke test, saying so with
  its key in the check's result lines, when a smoke test with the same key
  passed before. The key covers the built disk, kernel and initramfs by
  their bytes; the files under `scripts/on-audit`, `scripts/during-make`,
  `scripts/lib`, `config`, `tests/smoke` and `tools/imagecmp` by their
  committed blobs; and QEMU's version and UEFI firmware. A pass leaves an
  empty file named by its key in `solibre-smoke-passed/` of the
  repository's common folder, which its worktrees share. With any of
  those files changed and not committed there is no key, and the test
  runs. `make smoke` always runs it. Acceptance: by hand, a second audit of
  a tree whose disk didn't change skips the smoke test.

## Interfaces

`python -m tools.imagecmp serve`, added to the usage text as
`       imagecmp serve`:

- Reads requests from standard input, one a line: the words of a
  `compare`, `decode` or `encode` command line, separated by single
  spaces (no word holds a space). For each it writes one line to standard
  output, the status `main` returns for those words (`0`, `1` or `2`), and
  flushes it before reading the next request.
- Writes nothing else to standard output: `compare`'s `<n>% match` line is
  left out. A request's messages go to standard error as the command
  prints them, a wrong one's usage text included.
- An empty request line, or one whose command is `serve`, is answered
  `2`. At the end of its input it exits 0. `serve` with arguments prints
  the usage text and exits 2.

Standard error of a smoke run gains R7's two lines, and, since each
comparer is a long step, step-log R10's lines for it: `start:` once it
has run 5 s, and its end line when it ends, `ok` when it exits 0 at the
end of its input and `failed` when it has to be killed. The audit's result
lines for the check are R14's, indented as every check's are.

## Quality requirements

- **Q1:** The finish audit's `smoke test` check takes at most 250 s, read
  from its time line `ok: smoke test (<n> s)` (baseline 319 to 326 s).
- **Q2:** In that run every row passes, with display-core Q3's and
  toolkit-demo Q4's frame-time limits, desktop Q5's 20-second launch
  limit and every row's time limit as they are.

## Constraints

- Bash 4.4 or later on the host, as `smoke-test.sh` requires; the guest
  lines use the edition's Bash 5.3 and toybox applets only.
- `tools/imagecmp` uses the standard library only, as today, and keeps
  its rule that only `__main__` touches files, arguments and the console.
- The comparer is a step of kind `compare` in the checkout instance
  (two-instances R36), through Instance's entry points.
- No bats tests: the Bash changes are tested by hand and by the real
  smoke run (mutation-scope R36); Python changes get pytest tests.
- Vendor sources are never changed.

## Assumptions

- Unattended decision: one comparer for the whole run, not one per boot,
  so it starts once. Not chosen: one per boot (the analysis's wording).
- Unattended decision: the comparer talks over its step's standard input
  and output. Not chosen: FIFOs in `/scratch`, which need their own
  clean-up.
- Unattended decision: the config rows fill the two longest rests, before
  `device helper killed` and before `seat restarts`, keeping their own
  order, since they don't use the display. Not chosen: a test-only init
  setting that shortens the quick-end window, which changes the OS.
- Unattended decision: R11 and R12 keep today's 1 s and 3 s as their
  limits, so no row is loosened. Not chosen: 5 s limits.
- Unattended decision: every `  time` line goes in the audit's log (about
  95 lines a run). Not chosen: only the slowest rows, or a separate file.
- Unattended decision: Q1's 250 s is about 70 s under the baseline, the
  low end of the analysis's estimates for the comparer and the rests.
  Not chosen: 280 s, which the waits alone could meet; 200 s, beyond the
  estimates.
- The mark entry of R10 is written at level 7, below the console level 4
  that `console log level` checks, so it isn't meant to reach the serial
  log; its text matches no row's or whole-log check's needle, so it is
  harmless if it does.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | R7 | A comparer failure has its own status, 3, so a comparison that expects a mismatch (`demo animates`) fails on it instead of passing | spec-reviewer round 1. |
| 2026-12-14 | Names and citations | Renamed by source-layout. | source-layout R25. |
| 2026-12-28 | R16 | The audit skips a smoke test whose disk, kernel, scripts and QEMU passed before. | An audit after a change that left the disk as it was booted it again, 4 minutes (process audit, 2026-12-28). |
