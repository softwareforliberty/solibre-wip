# Spec: controls-state-in-app-part-1

## Summary

The state of switches, checkboxes and radio groups, and the width a split
view's divider sets, move from the scene worker into the toolkit, in the app.
The worker forwards clicks, keys and drags and draws what the app last sent,
as it does for text, grids and sliders. Apps don't change: the widgets keep
their public API. A hung app's switches, checkboxes, radio groups and dividers
stop moving until it answers.

## Scope

**In scope:**

- `Switch`, `Checkbox`, `RadioGroup` and `SplitView`'s divider: the toolkit,
  the `app` interface and the worker.
- Their tests, two timed measurements, docs, glossary entries, a decision
  record, and the earlier specs' statements this reverses.

**Out of scope:**

- Keyboard focus, Tab, and the keys a control is pressed with, which stay the
  worker's (part 2).
- Removing the `switch`, `choice` and `divider` node kinds (part 3). They stay
  for drawing only.
- Buttons: the worker still recognizes and counts their clicks, and still
  drops a click the app's connection can't take.

## Definitions

Switch, Checkbox, Radio group, Split view, Slider, Pointer area and Linked
label are the glossary's.

- **Worker:** the scene worker.
- **Flip control:** a switch, a checkbox or a radio group.
- **Handler:** `Switch::OnFlipped`, `Checkbox::OnToggled`,
  `RadioGroup::OnSelected` or `SplitView::OnSidebarWidth`.
- **Waiting input:** the messages the toolkit finds on its connection in one
  read, which takes all that are there. Messages the worker itself still
  keeps come in a later read.
- **Known state:** the state of a flip control its app last set, or the one it
  had when its handler last ran, or would have run had one been set,
  whichever is later (before either, the one it was made with).
- **Kept inputs:** the 1,024 inputs the worker keeps in order while the app's
  connection can't take them (file-tracking R46, canvas-slider R3).

## Requirements

### The app holds the state

- **R1:** The worker changes no flip control's state and no divider's width.
  It draws those of the app's latest committed `set-switch`, `set-choice` or
  `set-divider`, each of which always applies. No message from the worker
  reports them: `flipped`, `chosen` and `divided` go, and so does the `seen`
  field of the three `set-` messages. The worker keeps only what affects
  drawing (hover and pressed looks, the resize cursor, the switch's move to a
  state the app sent) and, until part 2, the focus.
- **R2:** One test for each of the switch, checkbox, radio group and divider
  shows that the input reaches the app, and that the worker's frame shows the
  old state or width until the app sends the new one. The inputs are a click
  for each flip control, an arrow key too for the radio group, and a press and
  a drag for the divider.
- **R3:** While an app hangs, its flip controls and dividers keep their state
  and width on screen. They still show hover, pressed and the resize cursor.
  Once the app answers, its waiting input is applied in order.
- **R4:** The public API of `Switch`, `Checkbox`, `RadioGroup` and `SplitView`
  is unchanged, and no app's source changes for this task.
- **R5:** A replaced worker draws the app's state and width. A click or key
  the old worker had not yet sent is lost, and changes nothing. A divider's
  drag ends as R15 says.

### Clicks

- **R6:** The worker sends one `region` `clicked` naming the switch, the
  checkbox or the radio option for each of these, and no `pressed` or
  `released`:
  - a left press and release on it, its text included for a checkbox or an
    option, as today;
  - Space pressed and released on a focused switch or checkbox, under today's
    conditions (system-settings R12);
  - a click on a label linked to a switch or a checkbox (toolkit-polish R17).

  Its count is 1 however fast the clicks come, and it leaves the count of a
  button's clicks as it was: an exception to desktop R73. It carries the
  modifier keys held, as a button's `clicked` does.

  The toolkit then changes the state: a switch turns over; a checkbox goes
  from off or mixed to on, and from on to off; an option is selected, which
  changes nothing when it already was.
- **R7:** A click, a radio group's arrow key or a divider's press whose
  control is disabled, hidden or gone by the time the toolkit handles it
  changes nothing and starts no drag. For a key the control is the group; a
  collapsed pane's divider counts as hidden. Such a key, with its repeats and
  release, goes on to a list's keys or the window's `OnKey`, as a slider's
  does and as an arrow does today once the focused group is disabled.
- **R8:** Clicks on flip controls count in the kept inputs, in order with the
  rest. None is merged with another. Past 1,024 a further click is dropped, as
  a key is. A dropped click never leaves a wrong state on screen, since the
  screen shows the app's state: it is as if it wasn't made. Clicks kept for a
  window that has closed are dropped.
- **R9:** The toolkit applies every waiting click and arrow key of a flip
  control in order, so that `IsOn()`, `State()` and `Selected()` are right in
  any handler that runs between them. The control's own handler runs once,
  after its last waiting input is handled, and only when the state then
  differs from the known state. An input R7 ignores counts as handled, so the
  handler still runs when the control was disabled or hidden meanwhile; it
  doesn't when the control is gone, which here means destroyed: one the app
  took out of its window but still holds runs it. Nothing between is drawn. This holds for
  checkboxes and radio groups too, whose handler runs for every flip today.

  Acceptance: with the app stopped, two clicks on a switch leave it as it was
  and run no handler; three run `OnFlipped` once; clicks on options B, C and D
  of a group at A run `OnSelected` once, with D.
- **R10:** The app's `SetOn`, `SetState` and `SetSelected` and the user's
  input act in the order the app's loop handles them: an input handled after
  a set acts on the state it set. So no serial is needed: one process holds
  the state, and nothing else can change it meanwhile. Nothing is sent back
  for a set that changes nothing. A handler that sets its own control, as
  System Settings does when a variant is refused, decides what is drawn, and
  doesn't run again for it. A switch's or a checkbox's handler can do so even
  in a turn whose changes are full, since the input's own change already waits
  to be sent.

  Acceptance: a switch is off, a click on it waits, and the app calls
  `SetOn(true)` before reading it: the switch ends off, and `OnFlipped` runs
  once, with false.

### Radio group keys

- **R11:** With an option of a radio group focused, the worker sends Up, Down,
  Left and Right to the app as `key`, with or without modifiers held, as
  today; they count in the kept inputs. The toolkit selects the next (Down, Right) or previous (Up, Left) enabled option
  counted **from the selected one**, whichever option the `key` names, wrapping
  at the ends. Each repeat of a held key acts again. These keys, with their
  repeats and releases, reach neither the window's `OnKey` nor a list's keys,
  even when there is no other option to select, as today, except as R7 says.

  Acceptance: with A selected and focused and the app stopped, Down pressed
  twice selects C once it answers.
- **R12:** When a group's selection changes, by a click, a key or
  `SetSelected`, and the focus is on one of its options when the worker
  applies the change, the focus, and its ring, move to the selected option.
  Today a click leaves them on the old one. When the focus
  is no longer in the group, as after a Tab pressed while the app was busy,
  it stays where it is, and the change never takes it back. A group whose
  window lacks keyboard focus follows the same rule.

  The app's own `Focus` of a field or search field, or `Window::ClearFocus`, in
  the same turn, before or after the change, decides where the focus ends
  instead, unless the field is disabled or out of the window by the turn's end,
  when the call does nothing, as today. The move scrolls the option into view
  when an arrow key made the turn's last change of the selection, as today, and
  not for a click or `SetSelected`.

  Acceptance: an `OnSelected` that calls `Focus` on a field for option C
  leaves the field focused, after a click on C and after an arrow key to it.
- **R13:** Space on a focused radio option is taken by the worker, shows the
  option pressed, and sends nothing: by R12 the focused option is the selected
  one, and an option that only looks focused because the app is slow must not
  be selected again. Acceptance: with the app stopped, Down then Space
  selects B.

### Divider

- **R14:** A left press within 3 units of an enabled divider, outside a
  scroll bar's band (toolkit-demo R73) and begun with no other button held,
  starts a drag, unless R7 ignores it. While it holds, the pane's width is the
  width it had when the toolkit handled the press, plus the distance the
  pointer has moved across since the press, in units, rounded to a whole unit
  and held within the app's minimum and maximum. The distance is measured
  against something the drag doesn't move, so how late the app is doesn't
  change the result. The drag goes on outside the divider and the window. A
  `SetSidebarWidth` or `SetSidebarLimits` during a drag applies at once, and
  the next move sets the width by this rule again, under the new limits.

  Acceptance: a pane at 200 of 160 to 320, pressed and moved 50 right, is 250;
  500 right, 320; then back to 10 right, 210.

  The divider takes presses as a box that does so does, so a split view is
  under no button at any depth: adding one to a box already under a button is
  refused with `kControlUnderButton`, as `Button::SetContent` already refuses
  it.
- **R15:** The release's place counts as a last move, and the width stays. The
  drag also ends, keeping the width it last had, when the pane is collapsed,
  the divider is disabled or hidden (as in compact mode), its split view or
  window goes, the worker is replaced, or the display's core restarts. Moves
  after that do nothing until a new press. A collapsed pane expands at that
  width (toolkit-showcase R10).
- **R16:** `OnSidebarWidth` runs once for each change of the width by a drag,
  `SidebarWidth()` already giving it, and not for a move that leaves it as it
  was. Each waiting move counts, as a slider's does.
- **R17:** A divider's presses, drags and releases are kept as a slider's are
  (canvas-slider R3): in the kept inputs, drags in a row as the newest alone,
  the end of a press that was sent or kept always kept, and nothing of a press
  that was dropped.

### Tests and documents

- **R18:** Native tests cover each requirement above. Those of `flipped`,
  `chosen`, `divided` and `seen` go or are rewritten. Every reference image of
  these controls passes unchanged but `settings-hung`.
- **R19:** The smoke row `settings hung` checks, 2 seconds after the click on
  the stopped System Settings, that the screen is still `settings-dark`, the
  switch on; then, after `SIGCONT`, what it checks today. The reference
  `settings-hung.png` goes. Every other row passes unchanged, `theme to a
  stopped app` among them: it stops a test client, not System Settings.
- **R20:** `docs/architecture/gui.md` changes before the code, as it asks:
  - The GUI first goal and the Not responding bullet say that flip controls
    and dividers wait for a busy or hung app too.
  - Service-side behaviours drops the Switches, Checkboxes and radio groups,
    and Dividers bullets and the line on "What a flip does", and says the
    toolkit decides these as it decides a slider's value.
  - The Protocol section gives the interface's new version.
- **R21:** A decision record, 0048, amends 0032, which gains a
  `Status: amended by 0048` line. It says:
  - the state is the app's, as ADR 0039 decided for text, and what that costs
    while an app hangs;
  - 0032's reason for a node kind, state the worker changes while the app is
    busy, no longer holds for `choice` and `divider`; they and `switch` stay
    for drawing until the app handles the keys;
  - the worker still recognizes a pointer click, and counts a button's, while
    ADR 0039 has the toolkit count presses in text and grids: a click is input
    and needs the worker's layout, and only in text and grids does the count
    change something the app holds.
- **R22:** These pages say who changes the controls now: the toolkit's
  `docs/reference.md`, `how-to.md` and `explanation.md` and its public headers'
  comments; the display's `docs/reference.md`, which also describes the new
  version, what is kept, and R6's exception to a `clicked`'s count; System Settings' `docs/explanation.md`, and its
  `docs/how-to.md` under "Leave it running when it is stopped" (the switch
  doesn't move until the app runs again); the demo's `docs/reference.md`,
  whose Space row loses "selects a radio option" and whose keys gain the
  arrows that select one (R11, R13); the glossary's Switch, Checkbox, Radio group and Split view. `docs/README.md`
  lists the record and this spec.
- **R23:** Each earlier spec statement this changes gains a
  `Now: controls-state-in-app-part-1 R<n>` line and a change log row:
  - **system-settings:** Summary (R1), R1 (R20), R12 (R1, R6, R8), R13 (R1,
    R10), R14 (R9, R10), R31 (R3), R32 (R9), its `set-switch` and `flipped`
    message rows, the assumption that the core compares a `flipped`'s `on`
    (R9), and Smoke test (R19).
  - **toolkit-showcase:** the Flips at once definition, R9 (R14 to R17), R22
    (R6, R9), R23 (R6, R9, R11 to R13), R39 (R20), App interface, and the
    assumption on checkboxes and radio groups.
  - **toolkit-demo:** R26 (R11, R13), Scene nodes' `switch` row, and the
    Limits row on kept input (R8, R17).
  - **file-tracking:** Out of scope, R39 and R46. **canvas-slider:** R3, and
    Out of scope.
  - **scene-workers:** R6, Interfaces and messages, and Scene nodes' `divider`
    (R1, R14). **toolkit-parts:** R14, and its Smoke test, as desktop's, where
    they name `settings-hung`.
  - **files-app:** R39 and Toolkit messages' `focus-field` row (R12).
  - **desktop:** R73 and its `region` message row (R6).
  - **steadier-speed-checks:** the Timed program definition (Q1, Q2).
  - Any other the design finds.

## Interfaces

**App interface (`app.kdl`):** version 14, as master is at 13 with highest id
104.

- `flipped` (58), `chosen` (82) and `divided` (84) go, and their ids aren't
  used again. `set-switch` (57), `set-choice` (81) and `set-divider` (83) lose
  `seen`.
- `region` `clicked` also names a `switch` or `choice` node.
- A divider's press, drag, release and cancel travel as `box-pointer` (104),
  which then also names a `divider` node. If its fields don't serve R14, the
  design may use a message like it, at id 105.
- `focus-field` (61) carries R12's moves. It may gain what R12 needs: that the
  focus moves only from within the group, and whether the move scrolls.

**Worker interface (`worker.kdl`):** unchanged, at version 13.

Both are checked again before the first change to a schema.

## Quality requirements

Q1 and Q2 are one timed check of the audit, `controls speed`, run as `slider
speed` is, and no commit gate runs it. It fails when either figure does. They
are judged by `steadier-speed-checks`' shared rules: the fastest of five fresh
runs after a warm-up, with its headroom (1.10), quiet wait and retry, and
malloc keeping its freed pages (its R23). Each has
the app and the worker running together and the app otherwise idle, and its
figure is a run's p95.

- **Q1:** From the arrival at the worker of the release that ends a click on a
  switch to the first frame drawn with the state the app sent: at most 16.7 ms
  over 200 clicks.
- **Q2:** From the arrival of a divider's drag to the frame with the pane at
  its new width: at most 16.7 ms over 200 drags, in a 900 × 640 window at
  scale 2 whose split view holds a sidebar list of 20 rows and a page of 20
  wrapped labels.
- **Q3:** An app built against master 0cda2d73's toolkit runs unchanged
  against the new one: no exported name is removed and no public class or
  struct changes layout.

## Constraints

- C++23, no exceptions or RTTI, `std::expected`, as the toolkit is today.
- ADR 0039, and canvas-slider's slider as the example to follow.
- The user approved two changes to the audit: R19's smoke row, with its
  reference deleted, and one new timed check, `controls speed` (Q1, Q2).
  Nothing else in the audit, and nothing in the commit gate, breaches or
  Docker files, may change without asking the user again.
- The gate's `node-kinds` rule stays at thirteen kinds.
- The breach `box-pointer-no-seen` needs `box-pointer` to stay the last
  message of `app.kdl`, with its last two fields as they are. A new message
  goes before it.
- `vibe/basic-widgets` changes some of the same toolkit files. Whichever lands
  second rebases.

## Assumptions

The user decided on 2026-12-31: the worker recognizes clicks (R6), the app
hears only the last state after a hang (R9), and the three node kinds stay for
drawing (R1). On 2027-01-01 the user decided that the focus ring follows a
focused group's selection, for a click as for a key (R12; not chosen: for
arrow keys only), and accepted that a click past the 1,024 kept inputs is
dropped (R8), A2 and A4. The rest fill in details:

- **A1:** A click that waits for a removed control can reach a new control
  that took its node id in the same window, as a button's click can today.
- **A2:** A press on a divider with another button held starts nothing, where
  today it does. This is the slider's rule (canvas-slider R8).
- **A3:** More input than the connection holds comes in more than one read, so
  the handler can run once for each (R9). Today's `flipped` has the same
  limit.
- **A4:** `OnSidebarWidth` isn't limited to the last width after a hang (R16).
  The user's decision was about flip controls, and today it runs for each.
- **A5:** With a minimum width of 0, a drag to 0 hides the pane, as today,
  and a `SetSidebarLimits` during that drag then ends it: an exception to R14,
  as a pane of width 0 has no divider to drag.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2027-01-01 | R9 | Says that "gone" means destroyed, so a control taken out of its window but still held runs its handler | The design found the case open: `Container::Remove` gives the app the control back, its state changed |
| 2027-01-01 | R6, R22, R23 | A flip control's `clicked` has count 1 and leaves a button's count alone; the display's reference says so, and desktop R73 and its `region` row gain `Now:` lines | desktop R73 counts clicks in a row on any node (design-1 project-docs-reviewer 1) |
| 2027-01-01 | R12 | A `Focus` of a field disabled or out of the window by the turn's end doesn't stop the group's move | That call sends nothing today, so no ring would be drawn (design-1 architecture-reviewer 5) |
| 2027-01-01 | R6 | A flip control's `clicked` carries the modifier keys held | `app.kdl` says a `region`'s modifiers are the keys held, and a button's click carries them |
| 2027-01-01 | R23 | files-app's R39 and `focus-field` row are named without a condition | The design changes what the message says (design-1 project-docs-reviewer 2) |
| 2027-01-01 | R21 | The decision record is 0048, not 0047 | master's 0047 is now the record about Files |
| 2027-01-01 | R14 | A split view added to a box already under a button is refused | The toolkit's divider now takes presses; `Button::SetContent` already refused it |
| 2027-01-01 | R14 | A5: a minimum width of 0 is an exception | A pane of width 0 has no divider to drag, as today |
| 2027-01-01 | R10 | A switch's or a checkbox's handler can set its control back in a full turn | System Settings' set back after a failed `SetVariant` used to be refused there, and now goes through |
