# Measurements: gate-speed-3

Every time is a measured time: the median wall time of three warm runs on the
M4, taken once, at the finish. An entry builds each measurement and runs it
once, briefly, to show it works; the full measurement is not made before the
finish.

## Baseline

The audit at master 7e8eeb88, in
`.vibes/gate-speed-3/baseline-audit-7e8eeb88.log` (the lines each section
names are in it): 34,000 s in all (33,999 s by its `took:` line); `c mutation
tests` 23,069 s; `gate` 6,254 s; `fuzz` 1,378 s; `shell coverage` 1,146 s;
`smoke test` 303 s; `build outputs` 258 s; `c++ edges` 136 s; `vendor
sources pristine` 133 s; `text area speed` 93 s. Failed: `text area speed`.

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

## Q3: a mutation pass keyed on the program's inputs

**Command:** after a passing audit, `scripts/audit` on a tree that differs
from the audited one only in one test data file no C test program reads,
and read the `c mutation tests` line of its `took:` summary (the audit's
`gate` step is skipped by Q1's pass, and the programs' `not mutating
<program>: unchanged since it passed` lines on stderr count the programs
that kept their record).

**Compares:** that `c mutation tests` time against 10% of the baseline's
(23,069 s, line 5866 of
`.vibes/gate-speed-3/baseline-audit-7e8eeb88.log`), that is 2,307 s. Also
the `<n>` of the audit's R35 line, `reused <n> of <m> programs, unchanged
since they passed`, against `<m>` less the number of `inputs of <program>
unknown` lines (R28) in the same audit's stderr: they must be equal.

**Shown to work:** `scripts/test-one tests/scripts/audit.bats` passes its
cases that the recorder's digest is in the key, that a program whose inputs
are unchanged prints `unchanged` and is not mutated, and that a program
whose inputs are unknown is mutated and recorded nowhere. The full audit was
not run in this build (the brief forbids it).

| When | Runs (s) | Measured time (s) |
| --- | --- | --- |
| To be measured at the finish | | |

## Q1: the audit's `gate` step after a full-run pass

**Command:** after `scripts/check --all` passed on a clean checkout (leaving
its pass), `scripts/audit` on the same tree, and read the `gate` line of its
`took:` summary, which should be the line `ok: gate (already passed on this
tree)`.

**Compares:** that time, at most 10 s, against the baseline's `gate`, 6,254 s
(line 3069).

**Shown to work:** `scripts/test-one tests/scripts/audit.bats` passes its
cases that the gate step is skipped, printing `ok: gate (already passed on
this tree)`, when check-all or the store passed this tree, and runs the gate
when either lookup fails or a file changed.

| When | Runs (s) | Measured time (s) |
| --- | --- | --- |
| To be measured at the finish | | |

## Q6: a commit run beside an audit

**Command:** start a child worktree's audit that is in its `c mutation
tests` check in the same instance, then in a gate copy of the parent a
commit run (`scripts/check`) of a one-source C++ change, and read its `took:
... in all` line; the same run alone is the reference.

**Compares:** the run beside the audit against the same run alone, at most
1.5 times.

**Shown to work:** `scripts/test-one tests/scripts/audit_priority.bats`
passes its cases that the audit's body carries `SOLIBRE_RUN_WEIGHT=10` while
the front's commands and `scripts/check` carry none, so a commit run's runs
keep weight 100 against the audit's 10 (about ten to one); the sandbox's own
tests (`step_sandbox.bats`) pass for the weight. The shared instance still
runs master's image, so a cgroup's `cpu.weight` was not read in a live run.

| When | Runs (s) beside; alone | Ratio |
| --- | --- | --- |
| To be measured at the finish | | |

## Q7: the audit's other checks at lower priority

**Command:** each audit check but `gate` and `c mutation tests`, run alone
at the audit's priority (`scripts/audit` with the check's line only), read
from its `took:` line.

**Compares:** each against the same check's `ok:` or `took:` line in the
baseline, at most 5% longer. The baseline's times (`.vibes/gate-speed-3/
baseline-audit-7e8eeb88.log`, lines 3071 to 6978): build 5 s, vendor sources
pristine 133 s, smoke test 303 s, build outputs 258 s, udev imports 1 s,
helper imports 0 s, c++ edges 136 s, fuzz 1,378 s, disk manifest 22 s,
amd64 image 1 s, amd64 tools 25 s, make targets 0 s, secrets in history 1 s,
duplication 1 s, c complexity 1 s, python complexity 1 s, python dead code
0 s, python mutation tests 0 s, shell coverage 1,146 s, udev tests as
display 2 s, device folder tests 2 s, process helper tests 6 s, text area
speed 93 s (failed).

**Shown to work:** `scripts/test-one tests/scripts/audit_priority.bats`
passes its cases that `smoke test` and `text area speed` run through
`at_start_priority` (weight 100, then 10 again) and that every other check
runs as before.

| When | Runs (s) | Measured time (s) |
| --- | --- | --- |
| To be measured at the finish | | |
