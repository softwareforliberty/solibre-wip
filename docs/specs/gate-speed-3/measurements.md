# Measurements: gate-speed-3

Every time is a measured time: the median wall time of three warm runs on the
M4, taken once, at the finish. An entry builds each measurement and runs it
once, briefly, to show it works; the full measurement is not made before the
finish.

## Q4: a commit run that changes only the Makefile

**Command:** touch the Makefile in a clean checkout, then `scripts/check`
(a commit run), and read the `shell tests` line of its `took:` summary.

**Compares:** that `shell tests` time, at most 300 s, against the baseline's
slowest heavy bats job, the longest `ok: bats tests/scripts/<heavy file>`
line of the baseline audit's `gate` step in
`.vibes/gate-speed-3/baseline-audit.log` (lines 2737 and 2741 give 562 s and
575 s for `smoke_test.bats`).

**Shown to work:** `scripts/test-one tests/scripts/check_bats_selection.bats`
passes its test that a commit run runs no heavy bats file whatever changed,
including a change to the `Dockerfile` or to anything under `docker/`, and
prints one `skipped: <file>, which only a full run runs` line for each of
the four.

| When | Runs (s) | Measured time (s) |
| --- | --- | --- |
| To be measured at the finish | | |

## Q2: clang-tidy in a check-all child

**Command:** in a check-all child worktree, after a passing full run in its
parent on the same tree, `scripts/check --all` (the child's full run), and
read the `c++ lint` line of its `took:` summary, and the number of sources
`scripts/tidy-cached.sh` analysed (the lines of its cache that are new).

**Compares:** that `c++ lint` time, at most 300 s, against the baseline's
`c++ lint`, line 2536 of `.vibes/gate-speed-3/baseline-audit.log` (3836 s),
and the count of sources analysed, which is 0.

**Shown to work:** `scripts/test-one tests/scripts/check_cxx.bats` passes
its tests that `tidy_read` is 0 in a full run but a check-all or audit
child's, and that `cxx_lint` gives its step `TIDY_READ=1` there and `0`
elsewhere.

| When | Runs (s) | Measured time (s) | Sources analysed |
| --- | --- | --- | --- |
| To be measured at the finish | | | |

## Q5: one check alone

**Command:** on a clean checkout, `scripts/check --all --only <name>` for
every host check (every `host_check` line of `scripts/check`) and every step
check, each read from its `took:` summary.

**Compares:** each host check's time, at most 5 s, and each step check's
time, at most 20 s more than that check's `ok:` line in the baseline's `gate`
step in `.vibes/gate-speed-3/baseline-audit.log` (lines 2476 to 2722, such as
`shell lint` 267 s on line 2488).

**Shown to work:** `scripts/check --all --only 'bundle ids'` on this
checkout printed `ok: bundle ids (0 s)` and `took: 2 s in all`, with no
Docker call; `scripts/test-one tests/scripts/check_only.bats` passes its
test that every host check named alone passes with an Instance whose every
call fails.

| When | Runs (s) | Measured time (s) |
| --- | --- | --- |
| To be measured at the finish | | |
