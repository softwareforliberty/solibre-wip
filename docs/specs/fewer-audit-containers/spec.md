# Spec: fewer-audit-containers

## Summary

The audit starts about 570 containers: two per mutated C and C++ test
program (233 programs in vibe 6's audit), one per shell coverage job, and
one per call of most other steps. A start with the checkout and the
volumes mounted costs 0.35 to 0.43 s, a `docker exec` 0.02 s, so the
starts cost 3 to 4 minutes an audit. This task scores every program in
one kept container and runs the plain steps in the checkout's gate
container, keeping a container of its own for each program's mutants,
which must never share one. It is small next to the Mull runs themselves;
it is done for tidiness as much as time.

Deferred, 2026-12-02, by the user's choice: it saves 2 to 4 minutes an
audit, and the Mull step it changes has just been made to run two
programs at once, which saves far more. Measure that first; this draft is
kept to start from.

## Scope

**In scope:** `scripts/audit`, `scripts/check`'s `gate_container` and
`dev` (shared, not copied), `scripts/check-cleanup` and
`scripts/prune-checkouts.sh` for the kept scoring container's name, their
tests, the README's container table.

**Out of scope:** the per-program Mull container (`MULL_PROGRAM`, run as
its container's first process with `--limited`), the steps that need
settings of their own (the network, `--platform linux/amd64`, dropped
capabilities and `KEPT_CAPS`, `--limited`), and the gate's `dev_obj`
(cut 3 of the note, tidying only).

## Requirements

- **R1:** Each mutated program is scored by `docker exec` in one kept
  container per checkout, `myfoss-os-audit-score<suffix>`, offline, with
  the checkout read-only and the objects volume, started only when it is
  missing, stopped, or on another image or folder, as `gate_container`
  decides by its label. Its score lines and its `mull-passed` record are
  byte for byte what they are today (R29 of test-scaffolding).
- **R2:** The audit's steps that need no settings of their own run by
  `docker exec` in the checkout's gate container, each with a scratch
  `TMPDIR` of its own removed after it, through the gate's own
  `gate_container` and `dev`.
- **R3:** The shell coverage jobs run by `docker exec` in the gate
  container, `COVERAGE_JOBS` at once, each with its own scratch folder and
  `BATS_SHARD`; first checked that no bats file relies on a container of
  its own (a fixed path under `/tmp`, killing processes by name).
  Now: mutation-scope R26, R36.
- **R4:** `scripts/check-cleanup` and `scripts/prune-checkouts.sh` remove
  the scoring container with a removed worktree's other names.
- **R5:** The audit's step times before and after, from one warm audit of
  the same commit each, are recorded in this folder's `measurements.md`.

## Quality requirements

- **Q1:** The audit starts at least 300 fewer containers.

## Open questions

- **Q1:** Do R1 to R3 still pay once the Mull programs run side by side
  (`mull-in-parallel.md`), which may cut the step far more? Decide from
  the measurement audit before the design.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-12 | R3 | R3 gains `Now: mutation-scope R26.` (the audit no longer runs shell coverage) | mutation-scope R27 |
| 2026-12-13 | R3 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
