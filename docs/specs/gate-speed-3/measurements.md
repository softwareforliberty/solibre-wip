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
the Makefile's `Dockerfile` and `docker/` neighbours included, and prints one
`skipped: <file>, which only a full run runs` line for each of the four.

| When | Runs (s) | Measured time (s) |
| --- | --- | --- |
| To be measured at the finish | | |
