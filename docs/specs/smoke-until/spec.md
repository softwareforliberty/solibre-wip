# Spec: smoke-until

## Summary

`tests/scripts/smoke_test.bats` runs the whole of `scripts/smoke-test.sh`,
three boots against a fake QEMU, about 250 times, though most of its tests
look at one row of one boot. It took 47 and 70 minutes alone on 2026-11-30,
and it runs in the commit gate whenever a smoke script changes, and again
under kcov in the audit's shell coverage. This task lets a run name the
boot and the row it needs, so the script runs only that boot and stops
after that row, and makes each test that checks one row name it. A run
that names nothing is unchanged, so `make smoke-test`, the audit's smoke
step and a run by hand behave as before. Builders and the audit gain the
time.

## Scope

**In scope:**

- `scripts/smoke-test.sh` and `tests/scripts/smoke_test.bats`.
- `docs/README.md`'s Specs list, and this folder's `measurements.md`.

**Out of scope:**

- The boots' steps, checks and limits themselves: no row is added,
  removed, renamed or given another limit.
- The fake QEMU's behaviour, beyond what a run of one boot needs.
- `scripts/check`'s `SLOW_BATS` entry and shards, and the audit's
  `COVERAGE_SLOW`.

## Definitions

- **Boot:** one of the smoke test's three boots, named `uefi` (the first
  UEFI boot, `SESSION_STEPS`), `scale2` (the UEFI boot at scale 2,
  `SCALE2_STEPS`) and `direct` (the direct boot, `DIRECT_CHECKS`).
- **Row:** a step a boot reports with `PASS` or `FAIL`: `shell prompt`
  and each label of the boot's step list for a UEFI boot, and each label
  of `DIRECT_CHECKS` for the direct boot.
- **Log checks:** what a boot checks in its serial log after its session:
  `UEFI_CHECKS`, the mount table and `UEFI_ABSENT` for a UEFI boot; for
  the direct boot, its checks are its rows.
- **Stop point:** the value of `SMOKE_UNTIL`, `<boot>` or `<boot>:<row>`.
- **Warm:** as gate-speed-2 defines it.

## Requirements

### Running part of the smoke test

- **R1:** With `SMOKE_UNTIL` unset or empty, `scripts/smoke-test.sh` runs
  and prints exactly what it did before this task.
  - Accept: every test of `smoke_test.bats` that leaves it unset passes
    unchanged.
  Now: mutation-scope R36.
- **R2:** With a stop point, the script runs only the named boot. It
  doesn't start QEMU for, copy a disk for, or print the heading of any
  other boot.
  - Accept: `SMOKE_UNTIL=direct` starts QEMU once, in direct mode, and
    prints only the direct boot's heading, rows and time.
- **R3:** With `<boot>:<row>`, a UEFI boot runs its session's rows in order
  up to and including the named row, reports them as before, and sends and
  reports nothing after it. It then stops QEMU as after a failed row,
  without waiting for it to power off, and runs its log checks on the log
  so far.
  - Accept: `SMOKE_UNTIL='uefi:worker identities'` prints `worker
    identities`' row and none after it, and its log checks pass on the
    fake's log.
- **R4:** With `direct:<row>`, the direct boot runs as before and reports
  its rows up to and including the named one; the rows after it, `no
  shell` and `QEMU exits on its own` are not reported.
- **R5:** The run's totals, the boot's time line and its verdict cover
  only what ran: it passes when every reported row passed, and on a
  failure it prints the serial logs of the boots that ran.
- **R6:** A stop point whose boot isn't `uefi`, `scale2` or `direct`, or
  whose row isn't a row of that boot, fails at once with status 2 and a
  line naming it, before starting QEMU, so a renamed row can't make a
  test pass by checking nothing.

### The tests

- **R7:** Each test of `smoke_test.bats` that runs the script and checks
  the rows of one boot sets the stop point to that boot and the last row
  it checks, unless it asserts that a row or text is absent, checks the
  run as a whole (its boots, scratch files, QEMU's end, its totals or what
  the fake recorded), or checks a log check, which leaves it at the boot
  alone. Every test still passes.
  Now: mutation-scope R36.
- **R8:** New tests cover R1 to R6, each naming `Covers: smoke-until
  R<n>`.

### Documents

- **R9:** `docs/README.md` lists this spec; `measurements.md` records the
  file's measured time before and after (Q1).

## Interfaces

- `scripts/smoke-test.sh`: usage, `BUILD_DIR`, `TIMEOUT`, `STEP_TIMEOUT`,
  `POWEROFF_TIMEOUT` and its output unchanged when `SMOKE_UNTIL` is unset;
  `SMOKE_UNTIL=<boot>[:<row>]` added.

## Quality requirements

- **Q1:** `scripts/test-one tests/scripts/smoke_test.bats`, warm and alone,
  takes at most half its time before this task.
  Now: mutation-scope R36.

## Constraints

- Bash, to the guides `scripts/smoke-test.sh` names; tests in
  `tests/scripts/smoke_test.bats`.
- desktop's Q5 and R70 lines (`boot <name>: <n> s`, `smoke test: <n> s`,
  the `time` lines) are unchanged.

## Assumptions

- Every init line the UEFI log checks look for comes before the shell's
  first prompt, so the checks pass on a session that stops early.
- Each test starts with a fresh fake folder, so a test that starts at the
  scale-2 boot sees no state of a first boot.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | R1, R7, Q1 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
