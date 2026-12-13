# Design: smoke-speed

## Kind of software

Scripts and a small Python tool: the architecture README alone ("anything
else, such as a script"), with a core and its edges where it pays. The
Bash guide's Architecture section says how boundaries are enforced: by
layout, names and `scripts/check-lines.sh` rules with breaches in
`scripts/breaches/`. The Python guide's rules hold for `tools/imagecmp`,
whose existing import rule (`tools/imagecmp/tests/test_imports.py`) stays.

## Approach

Three independent changes to the smoke run, plus the audit's log:

1. **Image comparer.** `tools/imagecmp` gains a `serve` command that
   answers one request a line on its standard input, keeps decoded
   reference PNGs while their size and modification time are unchanged,
   and answers a compare with a match test that stops at the first sign
   the images can't match (same status as the full share, which the CLI
   still prints). A new sourced file, `scripts/smoke-comparer.sh`, owns
   the one comparer process: a Bash coproc running `instance::step
   compare --stdin -- python -m tools.imagecmp serve`, opened at the first
   UEFI boot and closed by the run's cleanup. `smoke::imagecmp`, the one
   function every comparison already goes through, calls it.
2. **Guest waits.** A new sourced file, `scripts/smoke-kmsg.sh`, builds
   the guest text of every kernel log scan: a found scan breaks at its
   first match (R9); an absence scan writes a mark entry at level 7 and
   reads to it (R10). `smoke::await_gone` and `orphans reaped` poll in the
   guest every 0.2 s within today's limits (R11, R12). The apps-record
   waits send one guest loop each (R13).
3. **Row order.** `SESSION_STEPS` in `smoke-test.sh` is reordered as R2
   says; the rest helper (`smoke::rest_display`) is unchanged, and now
   mostly finds the rest already over (R3).
4. **Audit log.** `scripts/audit` runs the check through a function that
   keeps the script's output in a file and appends its `  time`, `boot`
   and `smoke test:` lines to the check's results (R14).

No decision record: each choice is local to the smoke scripts and cheap
to reverse.

Alternatives not chosen:

- FIFOs in `/scratch` for the comparer: a coproc on the step's own
  standard input and output needs no files and no clean-up of its own.
- One comparer per boot: two starts for nothing (spec Assumptions).
- Comparing on the host: two-instances R36 and display-core R45 keep the
  comparison in the instance and no new host tool.
- Toybox `dmesg` for the scans: it is disabled in the edition
  (console-shell's disabled applets); enabling it changes the OS.
- `read -t 0.2` idle timeouts: under emulation a 0.2 s pause between two
  reads of the ring can end a scan early, and an absence scan would then
  pass wrongly.
- Polling the apps record from the host every 0.5 s: more serial lines
  during a launch, which desktop's design kept rare; one guest loop sends
  one.

## Components

### Image tool (`tools/imagecmp`)

- **Job:** compare, decode and encode images; now also serve requests.
- **Depends on:** the standard library.
- **Interface:** `compare.screen_match(...) -> Result` as today, and
  `compare.matches(image, reference, regions, only, ignore) -> bool`,
  pure, equal to `screen_match(...).matched` for every input, returning
  at the first pixel that settles it (a bad pixel inside `only` or
  `regions`, or more bad pixels than 0.5% of the whole allows).
  `__main__.main(argv) -> int` gains `["serve"]`: it reads `sys.stdin`
  line by line, runs each request through the same command code with the
  `<n>% match` line suppressed and `matches` in place of `screen_match`,
  writes the status and flushes. PNG reads go through a cache in
  `__main__`, keyed by path and checked by `(st_size, st_mtime_ns)`; PPM
  reads (the screendumps) are never cached.
- **Entry points:** the command line `python -m tools.imagecmp`; for
  tests and `tools/icongen`, the modules `compare`, `png`, `ppm` and
  `__main__.main`, as today.

### Comparer client (`scripts/smoke-comparer.sh`, new)

- **Job:** own the run's instance for compare steps and its one image
  comparer: open and close the instance, start the comparer, send a
  request and read its reply, end it.
- **Depends on:** Instance's entry point (`instance::open`, `instance::step`,
  `instance::close`); it sources `scripts/lib/instance/instance.bash`
  itself. Nothing in it calls `smoke-display.sh`.
- **Interface:** `smoke::open_instance` and `smoke::close_instance`, moved
  here unchanged from `smoke-display.sh` (their comment says they exist
  for the compare steps); `smoke::comparer_open` (start one if none runs;
  opens the instance first), `smoke::comparer_call <words>...` (returns
  the reply's status; on a comparer failure prints R7's line, ends the
  comparer and returns 3, which a row expecting a mismatch must not take
  for the status 1 of one; starts one first if none runs),
  `smoke::comparer_close` (closes its input, waits up to 5 s for the step,
  then kills the host's `docker exec`; safe to call twice). Instance has
  no entry point that ends one step, so a comparer killed after a
  failure may run on in the container until `instance::close` ends the
  run's processes (spec R4); the next comparer starts beside it.
- **Entry points:** `smoke::open_instance`, `smoke::close_instance` and the
  three `smoke::comparer_*` functions. Its private functions and globals
  start with `_smoke_comparer::` and `_SMOKE_COMPARER_`.

### Kernel log scans (`scripts/smoke-kmsg.sh`, new)

- **Job:** build the guest text of every kernel log scan.
- **Depends on:** nothing (it prints text).
- **Interface:** `smoke::kmsg_find <glob>` prints a guest command that
  reads `/virtual/devices/kmsg` with today's 1 s idle limit and prints
  `kmsg-found <entry>` for the first entry matching the `case` glob, then
  stops. `smoke::kmsg_absent <glob>` prints a guest command that writes
  `<7>smoke: mark <t>` to the kernel log (`t` the guest's
  `$EPOCHREALTIME`, so each mark is its own with no host state), reads
  with a 5 s idle limit, prints `kmsg-hit <entry>` for each
  match and `kmsg-marked` at its mark, then stops. Callers parse those
  lines: a found scan passes on a `kmsg-found` line; an absence scan
  passes on `kmsg-marked` with no `kmsg-hit`.
- **Entry points:** the two functions.

### Smoke parts (`smoke-display.sh`, `smoke-windows.sh`, `smoke-desktop.sh`, `smoke-config.sh`)

- **Job:** the rows, as today.
- **Changes:** `smoke-display.sh` sources `smoke-comparer.sh` in place
  of Instance's library, and loses `smoke::open_instance` and
  `smoke::close_instance` to it; `smoke::imagecmp` calls
  `smoke::comparer_call`;
  `smoke::screen_matches` sleeps `SMOKE_SCREEN_POLL` (0.25 s, a test may
  set it) between polls (R6). Every `exec 9</virtual/devices/kmsg` loop
  and `config heals`' `timeout 2 cat` become `smoke::kmsg_find` or
  `smoke::kmsg_absent` (R9, R10). `smoke::await_gone` sends a guest loop
  of five looks 0.2 s apart (R11). `smoke::await_apps` and
  `smoke::await_no_apps` send one guest loop that reads `core/apps` with
  `read` and Bash's `=~` every 0.25 s (R13), its step limit the wait's
  seconds plus 5; `DESKTOP_LAUNCH_POLL` goes.
- **Entry points:** the `step_*` functions `smoke-test.sh` lists, as
  today.

### Session (`scripts/smoke-test.sh`)

- **Job:** the run, as today.
- **Changes:** sources `smoke-kmsg.sh`; `SESSION_STEPS` in R2's order;
  `step_orphans`' line polls (R12); `uefi_boot` calls
  `smoke::comparer_open` in the main shell before QEMU starts; `cleanup`
  calls `smoke::comparer_close` before `smoke::close_instance`.
- **Entry points:** the script.

### Audit (`scripts/audit`)

- **Job:** as today. **Change:** a function `smoke_test` runs
  `at_start_priority scripts/smoke-test.sh` with its standard output to a
  file in `CLEANUP_DIR`, prints that file, appends the lines matching
  `^(  time  |boot [a-z0-9]+: [0-9]+ s$|smoke test: )` to `RESULTS`, and
  returns the script's status; `check 'smoke test' smoke_test` calls it.

## Boundary types

- Host to comparer: one request line, words joined by single spaces;
  paths are the container's (`/scratch/...`, `/os/...`) as today.
  Comparer to host: one line, a decimal status. The client never parses
  anything else from the comparer.
- Host to guest: the scan text the kmsg builders print; guest to host: the
  `kmsg-found`, `kmsg-hit` and `kmsg-marked` lines inside `SESSION_OUT`.

## Flows

- **A screen match (R4 to R7):** `smoke::screen_matches` →
  `qmp::screendump` → `smoke::imagecmp compare ...` →
  `smoke::comparer_call` writes the request to the coproc, `read -t 60`
  for the reply → status; on no reply or end of output, R7's line,
  `smoke::comparer_close`, status 3. The next call opens a new comparer.
  In the comparer: parse words → `main` → `matches` against the cached
  reference → status line, flushed.
- **Start and end (R4):** `uefi_boot` → `smoke::comparer_open` →
  `smoke::open_instance` → coproc of the compare step. The run's
  cleanup (also on an interrupt) → `smoke::comparer_close` → the step
  ends; `instance::close` then ends anything the run left.
- **A kernel log scan (R9, R10):** a row builds its line with
  `step_line "...$(smoke::kmsg_find '<glob>')..."`, then checks
  `SESSION_OUT`.
- **Row order (R2, R3):** `run_session` walks `SESSION_STEPS`;
  `smoke::rest_display` still opens each kill row.
- **Audit (R14):** `check 'smoke test' smoke_test` → result lines printed
  after the check's end line by `check`.

## State and concurrency

- The comparer's pid and coproc file descriptors are globals of
  `smoke-comparer.sh`, changed only by its functions in the smoke test's
  main shell: `smoke::comparer_open` is called from `uefi_boot`, and no
  caller of `smoke::imagecmp` runs it in a subshell, so a restart is never
  lost with a subshell. Requests are strictly one at a time: each call
  reads its reply before returning.
- The comparer's reference cache is its own, for its lifetime.
- The kernel log scan builders hold no state, so they can run in the
  command substitutions that build a row's line.

## Errors

- The image tool reports a bad request or unreadable file by its status
  and standard error, as the CLI does; an unexpected exception ends the
  comparer, which the client sees as `ended` (R7).
- The client turns a comparer failure into a failed comparison and R7's
  line; the row then fails as on a mismatch, and its screendump is kept
  only if the encode, through a new comparer, works.
- A scan that never ends in the guest is bounded by `step_line`'s limit,
  as today; an absence scan with no mark prints neither line and fails.

## Dependencies

None new. The guest lines use Bash 5.3 builtins and toybox's `sleep`,
`seq` and `cat`, all in the edition.

## Testing

- **Image tool:** pytest in `tools/imagecmp/tests/` (`Covers: smoke-speed
  R<n>`). `test_compare.py`: `matches` equals `screen_match(...).matched`
  over the existing cases plus `only`, `regions`, `ignore`, a size
  mismatch and a share just over and under 99.5%. `test_cli.py`: `serve`
  answers a match `0`, a mismatch `1`, an empty line, `serve` and a bad
  option `2`, writes no share line, rereads a reference rewritten with a
  new size or time, exits 0 at end of input, and `serve x` exits 2; one
  test runs `python -m tools.imagecmp serve` as a process and reads a
  reply before closing its input (the flush).
- **Scripts:** no bats tests (spec Constraints). Each Bash entry is
  checked by hand with `SMOKE_UNTIL` runs of the rows it touches (for
  example `SMOKE_UNTIL=uefi:window close`), and R7 by killing the
  comparer's Python in the instance during a run. R1, R2 and R14 by the
  full run at the finish: its `PASS` labels against a base run's, and the
  audit log's result lines.
- **Q1, Q2:** measured once at the finish, from the finish audit.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Session, Smoke parts |
| R2 | Session |
| R3 | Smoke parts (`smoke::rest_display`, unchanged) |
| R4 | Comparer client, Session, Smoke parts (`smoke::imagecmp`) |
| R5 | Image tool (`serve`, cache, `matches`) |
| R6 | Smoke parts (`smoke::screen_matches`) |
| R7 | Comparer client |
| R8 | Image tool |
| R9 | Kernel log scans, Smoke parts |
| R10 | Kernel log scans, Smoke parts |
| R11 | Smoke parts (`smoke::await_gone`) |
| R12 | Session (`step_orphans`) |
| R13 | Smoke parts (`smoke::await_apps`, `await_no_apps`) |
| R14 | Audit |
| R15 | Earlier specs (documents) |
| Q1 | All, measured at the finish |
| Q2 | All, measured at the finish |

## Boundary rules

Each is a `scripts/check-lines.sh` rule run by `scripts/check` over
`scripts/smoke-*.sh`, with a breach in `scripts/breaches/`:

- `compare-step`: no file but `scripts/smoke-comparer.sh` runs a step of
  kind `compare` (`instance::step compare`). Breach: a direct
  `instance::step compare` in `smoke-display.sh`.
- `comparer-entry`: no file but `scripts/smoke-comparer.sh` names
  `_smoke_comparer::` or `_SMOKE_COMPARER_`. Breach: a call of a private
  comparer function from `smoke-display.sh`.
- `kmsg-scan`: no file but `scripts/smoke-kmsg.sh` reads the kernel log in
  a guest line (`</virtual/devices/kmsg` or `cat ... /virtual/devices/kmsg`).
  A line that only names the path, such as `worker identities`' list of
  allowed descriptors, is not a read. Breach: an `exec 9</virtual/devices/kmsg`
  loop in `smoke-windows.sh`.
- Kept as they are: only `tools/imagecmp/__main__.py` imports an edge
  module (`test_imports.py`); only Instance execs into a container
  (`docker-exec`).
- Outside each component, code uses only its entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | Comparer client | A comparer failure returns status 3, not 1; `smoke::differs` takes only 1 as a difference | spec R7, spec-reviewer round 1. |
| 2026-12-13 | Kind of software, Testing | Paths moved by source-layout. | source-layout R14. |
