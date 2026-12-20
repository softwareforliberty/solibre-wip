# Spec: lint-groups

## Summary

c++ lint lints each program group (the toolkit, the demo, the desktop,
Files and the rest) with that program's include folders, and it linted the
groups one after another, each an xargs pool of its own. A group with a few
slow sources left the processors idle while the next group waited: on
2026-12-19 a gate after a toolkit header change spent 1,239 s in c++ lint,
558 s of it in the toolkit group alone, before the others began.

## Requirements

- **R1:** c++ lint lints its groups side by side. Every clang-tidy runs in
  one of a fixed number of job slots that all the groups share
  (`scripts/lib/run-in-a-job-slot.sh`), as many as the processors and the
  free memory hold when the lint starts (memory-budget R1), so the groups
  together run no more clang-tidy at once than one group did.
- **R2:** Each group still reports its findings as soon as it ends
  (`step::report_now`), and the lint prints the groups' findings in the
  groups' order once all have ended.

Acceptance: 21 sources from the toolkit, desktop, Files and Spreadsheet
groups, linted with an empty cache at 3 jobs: 534 s one group after another,
313 s side by side (2026-12-20, `scripts/by-hand/run-clang-tidy-on-files.sh`).

## Out of scope

- Which include folders each group takes.
- The tidy cache's key (W50).

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
