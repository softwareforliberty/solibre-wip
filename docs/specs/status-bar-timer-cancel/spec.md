# Spec: status bar timer cancel

## Summary

A `StatusBar` ends a message that has a duration by a timer it sets on the
toolkit's timer queue. Today it keeps one timer, which sets itself again.
But a message that ends sooner than that timer adds a second one, because
the queue can't cancel a timer it holds. A run of shorter and shorter
messages leaves one waiting timer for each.

This task:
- gives the toolkit's timer queue a cancel, internal to the toolkit;
- has every status bar keep at most one timer waiting.

Message timing stays as it is. Apps that use `StatusBar` and
`Application::After` see no change.

This restores toolkit-polish-2's R13 to R15, which the user deferred on
2026-12-26 until file-tracking merged; they are now R4 to R8. R1 to R3
restore the timer queue's cancel. Toolkit-polish-2's round-1 draft called
that R18, and it was dropped before that spec was published.
Toolkit-polish's review raised it as resource-leak finding 3.

## Scope

**In scope:**

- Cancelling a timer in the toolkit's timer queue (`detail::Timers`),
  reached from the toolkit's own code through `detail::CoreAccess`.
- `StatusBar` keeping at most one timer waiting, and none when it shows no
  message or is destroyed.
- In toolkit-polish-2's spec, a `Now:` line on each removed requirement,
  with a change log row there:
  - R13 becomes `Now: status-bar-timer-cancel R4`;
  - R14 becomes `Now: status-bar-timer-cancel R5, R6`;
  - R15 becomes `Now: status-bar-timer-cancel R7, R8`.

**Out of scope:**

- Any change to the public API, including `Application::After`, which
  gains no cancel and keeps its signature (ADR 0016).
- Any other user of `Application::After`, which keeps its timers as they are.
- The display worker and the display service.
- A status bar's look, width, styles and sizes (toolkit-polish,
  toolkit-polish-2).

## Definitions

- **Timer queue:** the toolkit's internal queue of functions waiting to run
  once their delay has passed: `detail::Timers`, behind
  `Application::After`.
- **Waiting timer:** a timer in the timer queue that has neither run nor
  been cancelled.
- **Bar's timer:** a waiting timer a `StatusBar` set to end its message.

## Requirements

### Timer queue

- **R1:** The timer queue can cancel a waiting timer it holds:
  - A cancelled timer never runs.
  - The other waiting timers keep their deadlines, and they run in the same
    order as before: by deadline, with ties in the order they were set.
  - The earliest deadline the queue reports (`Next`) no longer counts the
    cancelled timer.
- **R2:** Cancelling a timer that has already run, has been taken out of
  the queue to run, or was already cancelled does nothing. In particular,
  it doesn't cancel any other timer.
- **R3:** The cancel is internal to the toolkit. No public header changes,
  and `Application::After` keeps its signature and behavior.

### Status bar messages

- **R4:** A status bar's messages end at the same moment as today:
  - at their duration, by the `Application`'s clock;
  - or sooner, by `ClearMessage` or a later `ShowMessage` (toolkit-parts
    R20, toolkit-polish R32).

  No message ends before its duration has passed, and none ends later than
  1 ms after it.
- **R5:** However many messages a bar shows, in any order of durations, at
  most one bar's timer is waiting at any time. When a message ends sooner
  than the waiting bar's timer, the bar cancels that timer and sets one for
  the new end.

  Acceptance: on a fake clock, 100 `ShowMessage` calls with durations
  falling from 100 s to 1 s leave the queue holding exactly one bar's
  timer, set for 1 s from the last call.
- **R6:** A bar that shows no message has no bar's timer waiting. This
  covers each of these cases:
  - after `ClearMessage`;
  - after a `ShowMessage` with no duration;
  - after its message ends at its duration.
- **R7:** A bar destroyed while a bar's timer waits cancels that timer, so
  nothing of the bar waits in the queue. A timer of the bar already taken
  out of the queue to run, when the bar goes, finds the bar gone and does
  nothing, as today.
- **R8:** A bar's timer can't be cancelled when its `Application` has no
  timer queue. In that case the cancel does nothing and doesn't fail. This
  covers each of these cases:
  - an `Application` that never connected, where `Application::After`
    already does nothing;
  - an `Application` being destroyed, which lets go of its windows and
    their widgets.

  Acceptance: destroying an `Application` whose window holds a bar still
  showing a message with a duration ends without a crash or a sanitizer
  finding. So does destroying a bar on an `Application` that never
  connected.

## Interfaces

None outside the toolkit: no public header, message or file format changes.

## Quality requirements

- **Q1:** Cancelling a timer takes no more than logarithmic time in the
  number of waiting timers, so it costs no more than setting one.
  Acceptance: `Timers::Cancel` finds the timer by a keyed lookup and never
  scans the queue. This is checked by reading the code in review.

## Constraints

- **Language:** C++23, built with Clang 18. No exceptions and no RTTI.
  `-Werror`, and the clang-tidy 23 checks of ADR 0042, which include naming
  the members of every aggregate initializer.
- **Code it touches**, under `src/libraries/org.solibre.toolkit/`:
  - `core/timers.{h,cc}`: `detail::Timers`;
  - `api/core_access.h` and `api/application.cc`: `detail::CoreAccess`, next
    to `CoreAccess::Now`;
  - `api/status_bar.cc`: `State`, `Arm` and `Tick`, and the destructor;
  - their tests, `tests/core/test_timers.cc` and
    `tests/api/test_status_bar.cc`;
  - no docs: the toolkit's docs describe a message only as showing "for a
    while" or "until the message ends" (`docs/reference.md`,
    `docs/how-to.md`), never its timer. The timer is internal, so they stay
    as they are.
- **Public headers:** `include/solibre/toolkit/` doesn't change (ADR 0016).
- **No nullable pointers** in what's added (ADR 0023).
- **Existing tests must keep passing**, in particular
  `TestOneTimerWaitsForTheCurrentDeadline` and
  `TestATimerThatOutlivesTheBarDoesNothing`.

## Assumptions

- The user's answer to toolkit-polish-2 Q1 (2026-12-26) stands: a
  cancellable timer inside the toolkit, with a narrow edit to
  `application.cc`. The brief, `.vibes/ideas/status-bar-timer-cancel-vibe.md`,
  carries it over.
- **The bar's destructor cancels its timer.** This goes beyond the old R15,
  which only asked that a late timer do nothing. Cancelling is what the
  bound in R5 needs. The old behavior stays for a timer already taken out
  to run.
- **No new decision record.** The change is internal, and ADR 0016 already
  governs the public surface.
- **Tests read the timer queue directly.** "At most one bar's timer
  waiting" is checked through the queue, using the test support the status
  bar tests already have for its clock.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
