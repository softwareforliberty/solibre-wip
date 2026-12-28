# Spec: heavy-turns

## Summary

vibes runs every audit, `check-all` and commit gate in a heavy slot
(`bin/heavy-slot`), one at a time on this machine, and an audit holds its
slot from start to end. On 2026-12-19 files-app's audit held it for 7.1 h
and a commit gate in another checkout waited 25,640 s for about 60 s of
work. The audit now gives the slot up for a moment between its parts, so a
waiting gate runs then and the audit goes on after it.

## Requirements

- **R1:** A run that holds a heavy slot gives a turn at most once every
  `HEAVY_TURN_SECONDS` (600 by default): it takes its line out of vibes'
  holders file, waits `HEAVY_TURN_GAP_SECONDS` (7 by default, longer than
  vibes' 5 s look) for a waiting run to take the slot, then takes a slot
  again by vibes' rules, waiting while all are held, and keeps its own line
  so vibes' release at the end still finds it. It changes the holders file
  only with vibes' lock held, and counts the slots as vibes does. A run
  that holds no slot gives no turn.
- **R2:** The audit gives a turn, when one is due, before each check.
- **R3:** In its C mutation tests, the audit gives a turn, when one is due,
  once every lane has finished its program and parked before the next one,
  or ended; no lane starts a program during the turn.
- **R4:** When other runs had the slot, the audit prints how long it waited
  to have it back.
- **R5:** A turn is also due when a commit gate waits: one whose live file
  (`.vibes/commit-gate/live`, its pid on the first line) is in a worktree of
  the repository, whose pid runs and holds no slot. The run looks for one at
  most once every `HEAVY_TURN_LOOK_SECONDS` (5 by default), and gives a turn
  for one at most once every `HEAVY_TURN_LEAST_SECONDS` (60 by default)
  after its last, so a live file whose pid another process took costs at
  most a gap a minute.
- **R6:** A run of every check (`gate.bash --all`), as the audit's `gate`
  check and vibes' `check-all` run it, gives a turn, when one is due,
  before each of its slow checks, as R2 gives one before each of the
  audit's.
- **R7:** In that run the C++ coverage pass is a step of its own after the
  unit tests, with a turn, when one is due, between them.
- **R8:** Taking its slot back after a turn, a run joins the back of vibes'
  queue of waiters (vibes 2effabf on) and takes a free slot only when fewer
  waiters stand ahead of it than slots are free. With a vibes that keeps no
  queue, it takes one as soon as one is free.
- **R9:** Every process of a run that holds a slot shares when the run last
  had it back, kept in the slots' folder for the slot's holder, so a turn
  the audit's gate check gives counts for the audit too, and the other way.
- **R10:** The audit gives no turn before a check when that check and those
  after it took less than `HEAVY_TURN_SECONDS` in its last run that ran
  them all; with no such run, R2 holds. A waiting gate then has the slot
  when the audit ends.

Acceptance: with one slot, a gate that waits behind an audit gets the slot
at the audit's next turn and the audit goes on after the gate ends; two
mutation lanes both stop between programs for the turn (2026-12-20, by a
probe that used vibes' own heavy_slots.sh as the waiting gate). With R5, a
gate that starts waiting 60 s or more after the audit's last turn has the
slot within about 5 s of the end of the audit's part; one sooner waits for
the 60 s (2026-12-21, by the same kind of probe: 5 s and 56 s).

## Out of scope

- Changing vibes: of its waiters only the commit gate leaves a mark (its live
  file), so a `check-all` or audit that waits still has its turn on the
  timer. A `heavy-slot` that recorded its waiters would let the audit skip
  turns nobody takes.
- Turns inside any other check.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-28 | R9, R10 | The last turn's time is shared by the run's processes; no turn before a short tail | Waits for the slot back were 25% of nine audits' time (11,013 s): the gate check's turns never reset the audit's timer, so a turn came due at once after it, before as little as a minute of checks (the user approved, 2026-12-28) |
| 2026-12-27 | R6 | Every `--all` run gives the turns, check-all's too, not only the audit's | A files-app commit waited 4,695 s behind ui-toolkit's check-all, which gave none |
| 2026-12-26 | R8 | A turn's retake joins the back of vibes' new queue of waiters | vibes 2effabf serves waiters in arrival order; a retake that ignored the queue would jump the gates it let in |
| 2026-12-26 | R6, R7, Out of scope | The audit's gate run gives turns between its checks, and between the tests and the C++ coverage pass | Commits waited 33 and 41 min behind toolkit-polish's own audits' gate check (W104 notes) |
| 2026-12-21 | R5, Out of scope | A waiting commit gate makes a turn due, at most once a minute | The user: gates waited 514 to 745 s behind pinned-folders' audit (W69) |
