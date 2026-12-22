# Spec: a pop-up menu no longer kills the display worker

## Summary

Opening any pop-up menu kills the app's display worker. The core logs
`buffer 3 is for window 2, which is not open` and kills the worker. The
worker is restarted, and the 4th pop-up ends the app. The user sees the
window flash and its scroll pane jump to the top, and no pop-up menu
appears. This happens on master with the toolkit demo's Pop-up button, and
it breaks every control that opens a pop-up menu, such as a select's list.

Cause, confirmed: the worker announces the pop-up menu's window with a
minimum width and height of 0. The worker protocol (`protocol/worker.kdl`)
allows only 64 and up, so the encoder refuses the window message. The
worker's port drops the refused message without a word and reports success.
The worker then sends the pop-up menu's buffers for a window the core was
never told about, and the core kills the worker. The diagnosis is in
`.vibes/debug-popup-kills-worker/diagnosis.md`.

## Scope

**In scope:**

- The window message the worker sends for a pop-up menu, whatever its size
  and wherever it is opened.
- What the worker does when the encoder refuses a message it sends to the
  core.

**Out of scope:**

- The protocol's ranges: `worker.kdl` doesn't change.
- How the core opens, places or closes a pop-up menu, apart from R4's
  position.
- An encoder refusal of a message the worker sends to an app
  (`Output::SendToApp`).
- The toolkit's select control and the demo pages that use pop-up menus,
  which other tasks change.

## Definitions

- **Pop-up menu:** as the glossary defines it.
- **Window message:** the `window` message the worker sends to the core to
  announce a window, before any buffer for that window.
- **Encoder-refused message:** a message the worker built that the
  protocol's encoder won't encode, because a field is outside its range.
  It is not a message the channel refused because it was full, which
  desktop's design (`docs/specs/desktop/design.md`, the worker's `ToCore`)
  sends again 16 ms later.
- **Killed worker:** the core logs a line such as
  `buffer <n> is for window <w>, which is not open` and ends the worker.

## Requirements

### Opening a pop-up menu

- **R1:** When an app opens a pop-up menu on its focused window, the worker
  sends the core a window message for the pop-up menu that the encoder
  accepts, before the pop-up menu's first buffer. The core opens the window
  and the worker isn't killed. Acceptance: window 1, 100 by 80, has the
  focus, and the app opens a one-item pop-up menu at the point (12, 34). The
  core opens the pop-up menu's window and logs no killed-worker line.
- **R2:** R1 holds for a pop-up menu anchored to a widget too, such as the
  demo's Pop-up button with three items.
- **R3:** A pop-up menu smaller than the protocol's minimum window size,
  such as one item 32 high, is shown at the size its items need, not made
  bigger to meet the minimum.
- **R4:** When the widget a pop-up menu opens below lies above or to the
  left of the window's top-left corner, such as a widget scrolled above the
  window's top, every field of the window message is still within the
  protocol's ranges, and R1 holds. A position below 0 is sent as 0, so the
  pop-up menu opens with its top (or left) at the top (or left) edge of the
  window's content, at the widget's other coordinate. This is the case
  toolkit-parts R24 doesn't cover: a widget outside the window's visible
  content. Acceptance: window 1, 100 by 80, opens a one-item pop-up menu
  below a widget at x 12 whose bottom is 20 above the top of window 1's
  content. The window message's x is 12 and its y is 0, and R1 holds.
- **R5:** Opening and closing a pop-up menu 5 times on the same window keeps
  the same worker, and the app keeps running.

### An encoder-refused message

- **R6:** When the encoder refuses a message the worker sends to the core,
  the worker writes one line to standard error,
  `display-worker: cannot send <the encoder's problem>`, and sends nothing
  for that message. The encoder's problem starts with the message's name.
  Acceptance: a window message with minimum width 0 gives the line
  `display-worker: cannot send window: min-width out of range`.
- **R7:** When the encoder-refused message is a window message, the worker
  forgets that window: it sends the core no buffer and no other message for
  it, so the core never kills the worker for it. When the window is a
  pop-up menu, the worker answers the app at once that none was picked, as
  for a pop-up menu that is dismissed. Acceptance: a pop-up menu whose
  window message is refused gives R6's line, no buffer for its window, and
  the app's answer of none, and the worker is not killed. This holds when
  the window is shown again on a new core channel. A refused window that is
  not a pop-up menu is forgotten and the app is told nothing: no message
  reaches that case today.
- **R8:** When the encoder refuses a message of a menu set, the worker
  writes R6's line once and doesn't send that menu set again until the
  app's menus change. A full channel still sends the set again 16 ms later,
  as desktop's design says. A new core channel is sent the set again, as
  its first. Acceptance: a menu set with one refused message
  gives R6's line once in 1 second, and the menu set is not sent again in that time.

## Interfaces

The standard-error line in R6, with the `display-worker: ` prefix of the
worker's other lines (scene-workers spec, Messages). No message, protocol
or API changes.

## Quality requirements

None.

## Constraints

- The display worker's code in `src/services/org.solibre.display/`:
  `display-worker/core/scene_tree.cc` (`SceneTrees::CreatePopUp`,
  `AnchorPlace`), `display-worker/core/worker.cc`, and
  `display-worker/sys/output.cc` (`Packet`, `Output::ToCore`).
- Tests in `tests/display-worker/core/test_worker.cc`, through the fake
  port (`fake_output.h`), and `tests/display-worker/sys/test_output.cc`.
- The protocol's minimum window side is the worker's `scene::kMinWindowSide`.

## Assumptions

- The core never reads a pop-up menu's minimum size, and accepts a 160 by
  32 pop-up menu whose minimum is 64 (diagnosis, H3). So meeting the
  protocol's minimum in the window message doesn't change the pop-up menu's
  size (R3).
- An encoder refusal is a bug in the worker's own message, so sending it
  again would fail the same way (R8).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-22 | R7, R8 | A refused window is also forgotten when shown again on a new channel; R8 says a new channel is sent the set again | Review round 1 |
