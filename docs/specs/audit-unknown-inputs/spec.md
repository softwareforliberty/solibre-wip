# Spec: audit-unknown-inputs

## Summary

The audit's `c mutation tests` check names, in its result lines, every C
test program whose inputs the recorder could not learn, and why, and counts
them. Today it writes those lines only to its step's stderr, which the
audit's log shows only when the check fails, so a passing audit hides which
programs are mutated every time because their inputs are unknown. Whoever
reads an audit log uses the result: to check gate-speed-3's Q3 from the log
alone, and to see which programs cost a full mutation on every audit.

## Scope

**In scope:**

- The `c mutation tests` check's result lines in `scripts/audit`.
- A new README bullet on that check's last result lines.

**Out of scope:**

- Making those programs traceable, or giving them input lists by hand.
- The step's stderr lines, which stay as they are.
- Any other check's output. Gate-speed-3 R14 and R35 still hold: the
  `reused` line stays the check's last result line. Gate-speed-3's
  Interfaces bullet on `scripts/audit`'s result lines gains a
  `Now: audit-unknown-inputs R1, R5.` line, as gate-speed-3 R26 does for
  changed requirements.

## Definitions

- **Result lines:** the lines a check appends to the audit's results file,
  which the audit's log shows whether the check passes or fails, as
  gate-speed-3 R35's `reused` line does.
- **Program with unknown inputs:** a program the check took up (gate-speed-3
  R35's `<m>`) whose recording ran but did not yield its inputs, so its pass
  key is `-` and it is mutated (gate-speed-3 R28): every outcome of the
  recorder other than exit status 0 with output starting `inputs `. These
  are exactly the programs for which the step writes
  `inputs of <program> unknown: <reason>` to stderr today.
- **Reason:** the text after `unknown ` when the recorder exited with status
  3 and printed `unknown <reason>`, such as `cannot trace process`;
  otherwise `recorder status <status>`, `<status>` being its exit status,
  `0` and `3` included. These are the texts the step writes to stderr today.

## Requirements

### Naming the programs

- **R1:** For each program with unknown inputs, the check's result lines
  hold one line `inputs unknown: <program>: <reason>`, in the order the
  check took the programs up. Acceptance: a run whose programs `sys/test_a`
  and `udev-device/test_device` both have the recorder exit with status 3
  and print `unknown cannot trace process` has `inputs unknown: sys/test_a: cannot trace process` and then
  `inputs unknown: udev-device/test_device: cannot trace process`.
- **R2:** A recorder outcome other than status 0 with `inputs ` output or
  status 3 with `unknown ` output gives reason `recorder status <status>`.
  Acceptance: a recorder exiting 1 gives
  `inputs unknown: <program>: recorder status 1`; one exiting 0 without
  `inputs ` output gives `inputs unknown: <program>: recorder status 0`.
- **R3:** A program whose mutation or scoring fails after its recording
  found its inputs unknown still has its R1 line. A program whose step
  fails before its recording runs, such as when its build fails, has no R1
  line and doesn't count in R5's `<k>`.
- **R4:** The step's stderr line `inputs of <program> unknown: <reason>`
  is unchanged.

### Counting them

- **R5:** After the R1 lines comes `inputs unknown for <k> of <m>
  programs`, `<k>` being the programs with R1 lines and `<m>` gate-speed-3
  R35's `<m>`, `0` included; then gate-speed-3 R35's `reused` line, which
  stays the check's last result line. Acceptance: 261 programs, 10 of them
  unknown, give `inputs unknown for 10 of 261 programs`, then the `reused`
  line; none unknown gives `inputs unknown for 0 of 261 programs`.
- **R6:** The R1 and R5 lines are printed whether the check passes or
  fails, and not when it stops before mutating any program, as R35's line.
  Now: mutation-scope R12.

### Documents

- **R7:** The README gains a bullet next to "The audit's fuzz check", on the
  audit's `c mutation tests` check, saying that its last result lines count
  the programs it reused (gate-speed-3 R35) and name each program whose
  inputs are unknown, which is mutated on every audit, with the reason.
  Now: mutation-scope R1.

## Interfaces

The end of `c mutation tests`' result lines:

```text
inputs unknown: <program>: <reason>
...
inputs unknown for <k> of <m> programs
reused <n> of <m> programs, unchanged since they passed
```

The R1 lines, then the R5 count line, then gate-speed-3 R35's line, last as
before. No command-line option, exit status or stderr line changes.

## Quality requirements

- **Q1:** After a passing audit, an audit in which no program's mutation
  key changed since that audit, with no pass record expired and no build
  or scorer input changed in between, shows `<n> + <k> = <m>` in its own
  log. Measured once at the finish, from a single audit.

## Constraints

- Bash in `scripts/audit`, keeping to its style and the languages/BASH
  guide; tests in `tests/scripts/audit.bats`, beside gate-speed-3 R35's.
- The recorder (`tools/inputtrace`) and its output don't change.
- The user's rules: no check removed; one shared store plus one instance
  per checkout.

## Assumptions

- The line formats follow R35's plain style, one fact per line, so a reader
  or a test can grep them. Not chosen: one line listing every program.
- The new lines come before R35's line, so gate-speed-3 R14 and R35 and the
  test that the `reused` line ends the check keep holding. Not chosen:
  after it, which would amend both.
- Like R35's count, the R1 lines can differ between two runs when a
  recording times out in one and not the other (gate-speed-3 R28's
  `timed out`): the program is then reused in one and mutated in the other
  anyway. test-scaffolding R29's same-lines rule holds whenever the
  recordings' outcomes are the same.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-12 | R6, R7 | R6 gains `Now: mutation-scope R12.` (the lines are printed with zero counts when no program is changed), R7 `Now: mutation-scope R1.` (the check takes up only the changed programs) | mutation-scope R23 |
