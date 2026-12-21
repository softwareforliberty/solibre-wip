# Spec: mutation-on-request

## Summary

The audit's `c mutation tests` check took most of every audit: a vibe's
first audit spent 58 min to 5.7 h in it (75 to 90% of the audit), and a
follow-up about 25 min (2026-12-19 to 2026-12-21). On 2026-12-21 the user
decided that mutation testing runs only when they ask for it by name.

## Requirements

- **R1:** The audit runs no mutation tests, and neither does the commit
  gate or `check-all`. The mutation check's functions stay in
  `scripts/on-audit/audit.bash`, which `scripts/by-hand/run-mutation-tests.sh`
  runs them through.
- **R2:** `scripts/by-hand/run-mutation-tests.sh` mutates every C test
  program, or with `--changed` only those whose inputs the branch changed
  against `master`, as the audit's check did (mutation-scope R1 to R7,
  R11). Any other argument is refused with exit 2.
- **R3:** The script's opening comment, the README and `CLAUDE.md` say it
  runs only when the user asks for mutation tests, never on its own in a
  vibe.

Acceptance: `scripts/on-audit/audit.bash`'s `audit_checks` has no
mutation check; `run-mutation-tests.sh --bogus` exits 2; `--changed`
reaches the body's selector through the start-priority relaunch.

## Out of scope

- Moving the mutation scripts out of `scripts/on-audit/mutation/`, whose
  name now says less than it did.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-21 | R1 to R3 | First version | The user: "Mutation testing simply takes far too long" |
