# Measurements: gate-speed-2

Every time is a measured time, as the spec defines it: the median wall time
of three warm runs on the M4, by `/usr/bin/time -p`. R12 to R18 and Q3 are
deferred (see the spec's change log), so nothing of clang-tidy's cache is
measured here.

## R1: the candidates

Taken 2026-11-30 by the stopped spike, each as `docker run --rm --network
none -e PYTHONDONTWRITEBYTECODE=1 -e BATS_SHARD=1/1 -v "$PWD:/os" -w /os
<image> bats <file>`, the options `bats_file_jobs` gives a file that isn't
sharded. The raw runs are kept in the vibes notes,
`gate-speed-2-spike-timings/r1.log`.

| File | Runs (s) | Measured time (s) | Joined |
| --- | --- | --- | --- |
| `tests/scripts/fuzz.bats` | 6.46, 6.45, 6.34 | 6.45 | yes |
| `tests/scripts/check_lines.bats` | 5.69, 5.49, 5.78 | 5.69 | yes |
| `tests/scripts/docs.bats` | 0.80, 0.90, 0.81 | 0.81 | yes |
| `tests/scripts/readme.bats` | 0.65, 0.67, 0.64 | 0.65 | yes |
| `tests/scripts/manifests.bats` | 0.53, 0.46, 0.48 | 0.48 | yes |

Each took at most 30 s, so all five joined and R7 split none.

## Q1: a warm static run with no change

`scripts/check --static` with no change, after one run to warm it.

| When | Runs (s) | Measured time (s) |
| --- | --- | --- |
| Before, at `b571c8dd` (2026-11-30) | 70.71, 77.07, 73.37 | 73.37 |
| After, at `3e3f579a` (2026-11-30) | 103.11, 82.83, 77.65 | 82.83 |

Q1 allows 60 s more; the static bats files cost 9.46 s, as they run in the
background beside the other checks. Every run passed.

## R8: the slow bats files

`d` was taken 2026-11-30 by the stopped spike: a warm commit run on one
change that triggers the file and no other slow file, three times as is and
three times with a scratch copy of the gate whose table gives the file no
paths, so it is skipped (`gate-speed-2-spike-timings/d.log`). `n` and `n'`
come from the replay below, over vibe 6's 32 commits, `a5e6e0e0..075ac4d8`,
of which 3 are of documents only and trigger nothing.

| File | Runs as is (s) | Runs skipped (s) | `d` (s) | `n` | `n'` | Saving | Narrowed |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `make_noop_build.bats` | 245.29, 288.15, 269.66 | 137.94, 138.46, 143.40 | 131 | 17 | 10 | 917 s, 15 min | by R10 only |
| `make_test_cache.bats` | 209.10, 208.85, 215.42 | 135.63, 135.73, 137.34 | 73 | 8 | 8 | 0 | no |
| `smoke_test.bats` | not taken | not taken | | 3 | 3 | 0 | no |

`make_noop_build.bats` copies all of `src/` but what its stand-ins replace
whole, so R9 finds no path it reads nothing under; R10's test named the
display protocol's four `.kdl` files, which `stand_in_shared` removes, and
its left-out paths now cover them, whatever the saving. Its 7 fewer runs
over vibe 6 are all theirs: the replay with today's table less that one
path gives `n'` = 17. `make_test_cache.bats` and `smoke_test.bats` save
nothing, so keep their paths, and `smoke_test.bats`'s `d` wasn't needed.

### The replay

For each commit of `git rev-list --reverse a5e6e0e0..075ac4d8`, the replay
skips one of documents only, by the spec's rule, and otherwise sources a
gate script, then for each file in its `SLOW_BATS` asks
`git diff --quiet <commit>^ <commit> -- <file> <paths> Dockerfile docker/`,
as `select_bats` asks of the working tree. It does that with the commit's
own `scripts/check` (`n`) and with this task's (`n'`).

## Q2

The replay's `n'` set holds every slow bats file of its `n` set on every
commit but the seven where only `make_noop_build.bats` was left out, each
for a change under the paths R10 added. The other checks' selection didn't
change, and the api docs check now builds on more changes (R6), not fewer.
So Q2 holds.
