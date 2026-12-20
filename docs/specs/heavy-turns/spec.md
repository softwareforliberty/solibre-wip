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

Acceptance: with one slot, a gate that waits behind an audit gets the slot
at the audit's next turn and the audit goes on after the gate ends; two
mutation lanes both stop between programs for the turn (2026-12-20, by a
probe that used vibes' own heavy_slots.sh as the waiting gate).

## Out of scope

- Changing vibes: waiters there leave no mark, so a turn is given on a timer,
  not only when a run waits. A `heavy-slot` that recorded its waiters would
  let the audit skip turns nobody takes.
- Turns inside a check, such as the gate step's own `gate.bash --all`.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
