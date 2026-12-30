# Spec: memory-budget

## Summary

On 2026-12-19 the Mac swapped 18.4 of its 19.4 GB of swap while files-app's
gate ran: the engine's VM had 10 GB, and inside it the checkout's runs
started one job per processor. Ten clang-tidy runs of toolkit tests at once
took 4.7 GB, and a coverage compile of a render test takes about 1.1 GB, so
two checkouts' runs at once wanted more than the VM held.

This task sizes every pool of jobs by the memory available as well as by the
processors, so the VM can shrink to about 7–8 GB and leave the Mac room.

Measured 2026-12-19 on a quiet machine: clang-tidy of `toolkit_core.cc`
622 MB (files-app's gates showed 480–702 MB a toolkit test); the largest
test program, `display-core/test_display_model`, 243 MB, most others
12–70 MB; a coverage compile of a files render test about 1.06 GB.

## Requirements

- **R1:** `scripts/lib/jobs-by-memory.sh <kind>` prints how many jobs of a
  kind to run at once: the processors (`nproc`), or `(MemAvailable − the
  reserve − the growth) / the kind's peak` when that is fewer, and never
  less than one. The growth is, for each clang-tidy, clang or cc1 process
  running, its kind's peak less what it holds now (W85, 2026-12-22).
  The kinds and their peaks in MB: `tidy` 1500, `compile` 1900 (both raised
  from 750 and 1100 on 2026-12-22, when the kernel killed clang-tidy at
  1.3–1.5 GB and test compiles at 1.7–1.8 GB: W85), `test` 400,
  `mutation` 2500. With `JOBS_AFTER_OOM` set, `tidy` and `compile` print one:
  `scripts/lib/again-if-killed-for-memory.sh` sets it to run the gate's tests
  again after a kill for memory, and the gate's C++ lint runs again at one
  job too. The reserve is `JOBS_RESERVE_MB`, 1024 by default. With
  no `MemAvailable` line in `/proc/meminfo` (or `MEMINFO`, for tests), it
  prints the processors.
- **R5:** In a sandboxed step, R1 also takes off what other steps' pools of
  the same container claimed and do not hold yet. Each call writes its
  step's claim, its count times its peak, to the folder `JOBS_CLAIMS`
  names, under a lock, and later calls take off each other step's claim
  less what that step's cgroup holds (`memory.current`); the step sandbox
  removes a claim when its step ends. A step's processes are in a namespace
  of their own, so the growth of R1 never saw another step's: a gate's lint
  and unit-test build sized 6 × 1100 and 6 × 1250 MB against 8.5 GB free,
  in the same second (2026-12-30). Outside a step it is as R1 says.
- **R2:** Each pool below takes its size from R1, unless a variable already
  names it:
  - the gate's C++ lint and the Makefile's edge lint: `tidy`;
  - `make build`, the gate's unit-test build, the named-test build, and the
    audit's builds for timing and for its run programs: `compile` (`JOBS`
    still wins for `make build`);
  - the test runner's programs: `test` (`TEST_JOBS` still wins);
  - each program's mutation build: `compile`, at most the step's four
    workers.
- **R3:** The describe make of the audit and the four Mull workers keep
  their sizes: the first is small, the second is set by mutation-scope R23.
- **R4:** parallel-checkouts R24 and R25 gain `Now: memory-budget R1.`

## Out of scope

- Lowering the engine's VM memory: the user does that by hand in Docker
  Desktop, then reruns `bin/capacity`.
- Mutating two programs at once (mutation-speed R3), which uses the
  `mutation` kind.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-30 | R5 | Pools of other steps count through claims. | Two steps' pools sized themselves against the same free memory. |
