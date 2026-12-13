# Spec: audit fixes on the two instances

## Summary

`scripts/audit` fails on `master` and on `vibe/two-instances` mostly for causes that predate the two instances (`.vibes/two-instances/already-on-base.md`, `.vibes/two-instances/audit-final.log`). This task makes a full, untrimmed audit pass on top of `vibe/two-instances`. That proves the instances carry vibe 6 (desktop), which resumes on top of it. It also fixes one flaky gate test and one prune gap found in the same runs.

## Scope

**In scope:**

- The six audit checks failing at `5550cd43`: build outputs, fuzz, amd64 tools, duplication and python complexity (on the base too), and shell coverage (the branch's, expected fixed by `76e0ebf8`).
- The gate test `tests/scripts/step_times.bats` 2, which failed once under load.
- `make prune-checkouts` leaving stale `-dev-amd64:<h>` image tags.
- A full `scripts/audit` with no `MUTATION_PROGRAMS` and no `FUZZ_TIME`, passing.

**Out of scope:**

- vibe 6's own work, and `vibe/desktop`'s commits beyond the two that apply cleanly (`24fafeff`, `d7e1a8d4`), taken as they are.
- CVE scans (off during early development) and the kernel version.
- Any change to the two instances' design (ADRs 0007 to 0009); R3's `ro` store and R8's collection are recorded in its spec and design (R10), not redesigned.

## Definitions

- **Full audit:** `scripts/audit` run from vibes' audit worktree of this branch, with neither `MUTATION_PROGRAMS` nor `FUZZ_TIME` set.

## Requirements

### The audit passes

- **R1:** The `build outputs` check passes, by `d7e1a8d4` as it is: `tests/build/component_rebuilds.bats` no longer touches stamps for the four archives (kdl, service-kit, config-lib, display-graphics), which are links into the store, but follows their key files. It tells what a change remade from the store's `tools.store build --name` and `tools.store link --program` lines, and gives the installed init programs (`stamps/init-early-boot`, `stamps/init-edition`) their stamps' times. Each test still fails when a change remakes more or less than it says.
  Now: mutation-scope R36.
- **R2:** The `fuzz` check passes. Every fuzz harness links, `fuzz_text_layout` included, which needs `init_linebreak` and the SheenBidi symbols. Taken from `24fafeff`.
- **R3:** The `amd64 tools` check passes. Its cause: the build tree's `toolchain/sysroot` is a link into the store's `builds/`, which the amd64 step did not see, so the link dangled and clang found no GCC installation. The amd64 step now sees the store read-only (`--store ro`), `amd64/<h>/` among it as before. In the amd64 step, `tests/build/toolchain.bats` 30 to 39 pass, and each still fails when the behaviour it names breaks: `throw`, `try`/`catch`, `typeid` or a downcast compiling; an upcast not compiling; a program not linking against the runtime with the loader as its interpreter; a program importing or defining an exception symbol; a reported throw not ending in SIGABRT; a failed hardening check not ending in SIGILL.
  Now: mutation-scope R36.
- **R4:** The `duplication` check passes with jscpd finding no clone: the lines shared by `tools/store/tests/test_cli.py` (50 to 57) and `tools/store/tests/test_vendor.py` (126 to 133) live in one place both use. Neither test loses an assertion.
- **R5:** The `python complexity` check passes: every function under `tools/` is within lizard's limits (CCN 10, 60 lines), `_searched_libraries` in `tools/store/programs.py` included, with its behaviour unchanged as its tests show.
- **R6:** The `shell coverage` check passes: every gate bats file passes under kcov and the summary line is written. `76e0ebf8` (tests run their scripts from files, as kcov's trace needs `BASH_SOURCE`) is the expected fix; any further kcov cause found is in scope.
  Now: mutation-scope R26, R36.

### The gate

- **R7:** `tests/scripts/step_times.bats` passes however loaded the machine is. A step's seconds are checked against the time it really took (or a clock the test controls), not against an exact number a slow machine overshoots. The tests still fail when the seconds are missing, wrong in form, or not the step's.
  Now: mutation-scope R36.

### Prune

- **R8:** The image collection (two-instances R6: after an image build, and in `make prune-checkouts`) also removes each `softwareforliberty-solibre-os-dev-amd64:<h>` image whose `<h>` is not the tag of a dev image a container uses, even when no dev image of that `<h>` is left, and drops the store's `amd64/<h>/` with it (two-instances R38). It keeps every `<h>` a container's dev image has. As for a dev image today: a removal prints nothing; a failed one prints `cleanup: could not remove ...` as today and changes no status; with `DRY_RUN`, prune collects no image, as today.

- **R10:** two-instances' spec and design say what R3 and R8 do: R6 and R38 (and the design's flow 1) collect an amd64 image, with its `amd64/<h>/`, whose `<h>` no container's dev image has, as well as with a dev image's removal; the design's Kinds table gives the `amd64` kind a read-only store. Each has a change log row citing audit-fixes.

### The whole audit

- **R9:** A full audit passes on this branch, every check of it. Started with the shared instance up, this checkout's instance existing and no other instance of the project, it leaves exactly 2 containers and 2 volumes of the project, and `docker events` over the run show no container or volume created or removed (two-instances Q1, stricter on purpose: removals count too).

## Constraints

- Vendor sources are never modified.
- The fixes go on `vibe/audit-fixes`, on top of `vibe/two-instances`; nothing is merged or pushed.
- A `vibe/desktop` commit this spec takes in is cherry-picked when it applies with no conflict (R1, R2); otherwise its fix is written again on this branch (R4, R5).
- Docker is reached only through Instance (two-instances' boundary rules).

## Assumptions

- Unattended decision: R7 may change the test or `scripts/step-times.sh`'s testability, but not what the gate prints. Not chosen: widening the regex to any number, which would stop it checking the seconds.
- Unattended decision: the six other `vibe/desktop` audit-fix commits are left out. The final audit shows their failures gone on the two instances (C mutation, the udev, device folder and helper tests), they remove clones that exist only on `vibe/desktop`, or, for `ede0c84f` (kcov sourcing), `76e0ebf8` replaces it (R6) (`.vibes/two-instances/vibe6-audit-fix-plan.md`).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-05 | R1 to R8 | First version | The user: fix vibe 6's audit trouble on top of the two instances |
| 2026-12-05 | R1, R3, R6, R8, R9 | R6 is shell coverage, the full audit moves to R9 with Q1's start; R1 says what d7e1a8d4 does; R3 names behaviour, all of 30 to 39; R8 says output, dry run, store and which collection | spec-reviewer, spec round 1 |
| 2026-12-05 | R10, Scope | R10 amends two-instances' R6, R38, flow 1 and Kinds table; the out-of-scope line allows it | project-docs-reviewer 1 and 2, rebuild round 1 |
| 2026-12-05 | R3 | R3 names its cause and the fix: the amd64 step sees the store read-only | builder, found by running the check |
| 2026-12-12 | R6 | R6 gains `Now: mutation-scope R26.` (the audit no longer runs shell coverage) | mutation-scope R27 |
| 2026-12-13 | R1, R3, R6, R7 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R4 | Paths moved by source-layout. | source-layout R14. |
