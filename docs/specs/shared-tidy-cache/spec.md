# Spec: shared-tidy-cache

## Summary

clang-tidy's cache of clean sources (gate-speed R2) lives in each
checkout's own build objects volume, so every new worktree starts cold:
every vibe's audit and check-all worktrees, and rules-bite's copies, lint
every C++ source again, 23 minutes on 2026-12-02. A key is a hash of
everything a source's result depends on, never of a checkout, so a key
found clean in one checkout holds in every other. This task keeps the
cache in one Docker volume that every checkout shares, as the compiler
cache already is. So that it doesn't grow without end as worktrees come
and go, each checkout lists the keys its last full lint used, and the
cleanup that removes a worktree's other Docker objects drops its list
and deletes every key no list holds.

## Scope

**In scope:** `scripts/check`, `scripts/tidy-cached.sh`,
`scripts/check-cleanup`, `scripts/prune-checkouts.sh`, a new
`scripts/tidy-cache-owners.sh`, their tests, the README, and
`docs/README.md`'s Specs list.

**Out of scope:** what the key holds (gate-speed R2, gate-speed-2 R12 to
R18); the header filter (a task of its own); the compiler cache.

## Definitions

- **Shared cache:** the Docker volume `myfoss-os-tidy-cache`, mounted at
  `/tidy-cache` in the containers that lint.
- **Owner:** a checkout, named by its suffix without the leading `-`
  (`gate-work-1a0345`), or `main` for a main checkout, whose suffix is
  empty. A gate's copy lints for its checkout, so it is that checkout's
  owner; a rules-bite copy is its own.
- **Owner list:** `owners/<owner>` in the shared cache: the keys the
  owner's last full lint found clean or took as clean, one a line.
- **Full lint:** `scripts/check`'s `c++ lint`, which runs every C++ host
  source through the cache. `scripts/tidy-one` isn't one.
- **Collecting:** deleting every key that no owner list, and no full lint
  still running, holds, and every record of a clean source whose key is
  gone.

## Requirements

- **R1:** `scripts/check` lints with the cache in the shared cache: its
  lint containers mount `myfoss-os-tidy-cache` at `/tidy-cache`, and
  `TIDY_CACHE` defaults to `/tidy-cache`.
  - Accept: the lint's container mounts the volume, and `TIDY_CACHE` is
    `/tidy-cache` when unset.
- **R2:** A full lint ends by replacing its owner's list with the keys of
  every source it found clean, or took as clean from the cache; a source
  with a finding has no key. A commit's lint that looks up only the
  sources its change reaches (lint-test-caches R28) adds its keys to the
  list instead. Other runs, such as `scripts/tidy-one`, leave the lists
  alone.
  - Accept: after a full lint of two clean sources, the owner's list holds
    exactly their two keys.
- **R3:** Every write to the shared cache is whole or not at all, so two
  checkouts linting at once never leave a part-written key or record.
- **R4:** `scripts/check-cleanup` in a throwaway copy drops the copy's own
  owner list, if any, and collects, before removing the copy's image.
- **R5:** `scripts/prune-checkouts.sh` drops the list of every owner that
  is neither `main` nor a live worktree's, printing
  `tidy-cache owner <owner>` for each, then collects; with `DRY_RUN` it
  prints and changes nothing. It needs this checkout's image to reach the
  volume; without it, it says so on stderr and drops nothing.
- **R6:** Collecting keeps every key an owner list or a running full lint
  holds, and only those, and every record whose key it keeps.
  - Accept: with owners `a` (keys 1, 2) and `b` (2, 3) and a running
    lint holding 4, dropping `a` deletes key 1 only.
- **R7:** `scripts/prune-checkouts.sh` knows `myfoss-os-tidy-cache`, so it
  isn't reported as an unknown volume.
- **R8:** The README says where the cache lives, that every checkout shares
  it, and how a gone worktree's part of it is removed; `docs/README.md`
  lists this spec.

## Quality requirements

- **Q1:** A fresh worktree's first `scripts/check`, with the shared cache
  filled by another checkout on the same tree, spends at most 5 minutes in
  `c++ lint`.

## Constraints

- POSIX sh for `tidy-cached.sh` and `tidy-cache-owners.sh`, which run in the
  build image; Bash for the rest, to the guides each names.
- A key or record missing is only a cache miss: a source is linted again,
  never taken as clean wrongly, whatever a collection deletes.

## Assumptions

- The first lint after this task fills the shared cache once, at the cost
  of one cold run; the old per-checkout caches are left in the build
  objects volumes, a few kilobytes each.
- Appending one short line to a file is atomic, so parallel clang-tidy runs
  can add their keys to one running list.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-28 | R2 | A commit's lint of the sources its change reaches adds its keys to the owner's list. | lint-test-caches R28: such a lint took the other sources as clean from the list's keys, which must stay. |
