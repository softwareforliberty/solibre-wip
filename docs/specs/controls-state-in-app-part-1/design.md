# Design: controls-state-in-app-part-1

Paths: `<D>` is `src/services/org.solibre.display`, `<W>` is
`<D>/display-worker/core`, `<K>` is `src/libraries/org.solibre.toolkit`.

## Kind of software

A library (the libraries guide) for the toolkit, whose public API and ABI
stay. The scene worker is an OS component. Both change only behind the
boundaries they have.

## Approach

**The toolkit decides, the worker draws,** as for the slider and the grid.
Record 0048 says why, and what it costs.

- **Flip controls:** the worker turns a click, Space or a linked label into
  `region` `clicked`, and sends a radio group's arrows as plain `key`s. The
  toolkit applies each in order and runs the control's handler after the last
  one waiting.
- **Divider:** to the worker's input code it is a box that takes the left
  button, so a slider's press path (`BoxPress`, `box-pointer`, the outbox's
  press rules, the toolkit's `BoxPresses`) serves it whole.
- **Focus:** `focus-field` gains two generic fields, which part 2 can drop.

The change is mostly removal: the worker loses the code that changes state,
and the toolkit the code that mirrored it.

Turned down:

- **A new divider message, id 105:** `box-pointer` has every field R14 needs
  once its place is measured from where the divider was at the press. A copy
  would need its own outbox and press rules.
- **Measuring from the divider where it is now, adding its movement back in
  the toolkit:** the toolkit can't know which width was on screen for a move.
- **Counting the clicks waiting in the worker:** it would keep state about the
  app's controls again. One read is what the toolkit can see (A3).
- **The toolkit tracking the focus, to decide R12 itself:** it hears the focus
  late, so a Tab it hasn't read yet would be undone. That is part 2's work.
- **Composing switch and choice from boxes now:** part 3's work.

## Components

### Protocol (`<D>/protocol/app.kdl`)

- **Job:** the wire messages. **Depends on:** nothing.
- **Interface, version 14:**
  - Gone: `flipped`, `chosen`, `divided`, and `seen` in the three `set-`
    messages. A comment says ids 58, 82 and 84 stay unused.
  - `region` `clicked` also names a `switch` or `choice`, always with count 1:
    an exception to desktop R73, which the spec's R6 states and R23 records.
  - `box-pointer` also names a `divider`, whose place is measured from its top
    left **as it was at the press**. Only the comment above it changes: it
    stays last, its fields as they are.
  - `focus-field` gains `within` (`i32`, -1 for none): a node holding the
    target, which the focus must be inside for the move to happen; and
    `reveal` (`bool`, default true): whether the move scrolls. One with
    `within` set stands outside files-app R39's "the last wins": each applies
    in turn, before the commit's app focus request (R23 records it).
- **Entry points:** the generated `protocol/app.h`.

### Worker scene tree (`<W>/scene_tree.*`, `frame.*`)

- **Job here:** hold what the app sent. **Depends on:** the protocol.
- **Interface:** `SceneTrees::Flip`, `Choose` and `Divide`, their change
  structs and the props' serials go. `SwitchProps`, `ChoiceProps` and
  `DividerProps` are then written only where a `set-` message is applied;
  other code reads them through const nodes (R1).
  - A commit's result gives its `within` moves as a list, apart from the one
    app focus request it can carry.
  - `ResolvedNode` loses the divider's width and limits. An enabled divider
    resolves as taking the left button, with its 3-unit grab zone as today.
- **Entry points:** `scene_tree.h`, `frame.h`.

### Worker input (`<W>/interaction.*`, `box_press.*`, `window_scene.*`, `worker.*`)

- **Job here:** recognize clicks, follow the divider's press, move the focus.
  **Depends on:** the frame and the scene tree.
- **Interface:**
  - `WindowScene::TakeFlips()` gives the flip controls clicked, in order, and
    `Worker` sends each as a kept `region`. It doesn't touch the click count
    of buttons (R6).
  - The radio arrows' code goes, so an arrow isn't taken (R11). Space on an
    option shows it pressed and gives nothing (R13).
  - `DragDivider` and its grab state go. A press in a divider's grab zone is a
    `BoxPress`, after the scroll bar's band and with no other button held.
    `BoxPress` keeps the divider's place at the press and measures from it. The
    resize cursor stays for as long as that press holds (R3, R14).
  - Whatever asks which buttons a node takes, such as `ButtonsHeldOn` and
    `Retain`, counts an enabled divider, so a commit never cancels a live drag
    and always cancels one whose divider was disabled, hidden or removed.
  - `WindowScene` applies `within` moves while it makes the frame, before the
    frame's difference from the last is taken. So the first frame with the new
    selection has its ring, with or without keyboard focus. They never touch
    a focus request still waiting for the window to gain the keyboard (R12).
- **Entry points:** `window_scene.h`, `worker.h`.

### Worker outbox (`<W>/app_outbox.*`)

- **Job here:** R8 and R17. **Depends on:** the protocol.
- **Interface:** `Send` can be told to keep a `region`, which only a flip
  control's is. A kept one is an input like a key: in order, never merged,
  dropped past 1,024, and dropped by `DropWindow`. Any other `region` is still
  dropped when it can't be sent. A divider's `box-pointer`s keep the newest
  drag; the rules for a press are unchanged.
- **Entry points:** `app_outbox.h`.

### Toolkit flip inputs (`<K>/core/flip_inputs.*`, new)

- **Job:** say when a control's last waiting input has been handled (R9).
  **Depends on:** the protocol types, node states and `NodeEvents`.
- **Interface:** `FlipInputs(messages, find)` is made at the start of a turn
  from one read. Each `region` `clicked` on a switch or choice, and each
  pressed arrow `key` whose focus is a radio option, belongs to a control: the
  switch or checkbox, or the option's group. It holds each as a
  `std::weak_ptr<NodeEvents>`, as `BoxPresses` does.
  `SettledBy(index)` gives the control to settle after that message, or none.
  It replaces `SupersededFlips`.
- **Entry points:** `flip_inputs.h`, used by `toolkit_core.cc` and its test.

### Toolkit dispatch (`<K>/core/dispatch.*`, `toolkit_core.*`, `box_presses.*`)

- **Job here:** take input to its control, in order. **Depends on:** the
  window model, node events.
- **Interface:**
  - `On(Flipped)`, `On(Chosen)` and `On(Divided)` go. `On(Region)` checks a
    switch or choice as `BoxPresses` checks a box: enabled in its window and
    not inside a hidden one (R7). Both use one function for it. Buttons stay
    as they are.
  - `BoxTakes` also serves a focused radio option: the key goes to its group,
    if the group passes that check. So its repeats and release are taken, and
    a key that isn't goes on as a slider's does (R7, R11).
  - `ToolkitCore::Turn` calls `NodeEvents::Settle()`, a virtual that does
    nothing by default, on the control `SettledBy` names.
- **Entry points:** `dispatch.h`, `toolkit_core.h`.

### Toolkit nodes (`<K>/core/node_state.*`, `widget_node.*`, `events.h`, `window_model.*`, `edits.*`, `looks.*`)

- **Job here:** the one record of each control's state. **Depends on:** the
  protocol, the scene rules.
- **Interface:**
  - `NodeState::Flip` and `Choose` lose their serial and mark the record to be
    sent. `Divide` loses its serial too, and sets the pane's width with the
    divider's. Like `FollowModel`, the three never fail for lack of room, as a
    user's input can't be refused. `Properties::seen`, and the `Flipped` and
    `Divided` events, go.
  - `WidgetNode` overrides `Settle()`. It holds a flip control's **known
    state** as one small integer: on or off, the check state, or the selected
    option's index, which a radio group's own box has no record of. The widget
    gives it a reader of the current value and the handler to run, and calls
    `NoteKnown(value)` when its public setter has succeeded, a set that
    changes nothing included. `Settle()` compares the reader's value with the
    known one; if they differ, it notes the new one, then runs the handler
    once. So a handler that sets its own control doesn't run again (R9, R10).
  - A set that changes nothing queues no message (R10).
  - `WindowModel::MoveFocusWithin(group, option, reveal)` keeps the turn's last
    move for each group, and never refuses one for lack of room. `EmitRequests`
    leaves a window's moves out only when it really sends the app's focus
    request or clear: a request for a field that is disabled or out of the
    window by then isn't sent, so the moves are (R12).
  - `DividerLook` takes the left button, so a divider that leaves its window
    ends its press, as a box does.
- **Entry points:** as today. Changes here stay small, as `vibe/basic-widgets`
  changes the same files.

### Toolkit widgets (`<K>/api/switch.cc`, `choice.cc`, `split_view.cc`; `<K>/core/divider_drag.h`, `radio_step.h`, new)

- **Job here:** each control's rule. **Depends on:** the core.
- **Interface:** the public headers change only in their comments (R4, Q3).
  - `NextOption(enabled, selected, step)`, pure: the next enabled option,
    wrapping, or the selected one when there is no other.
  - `Switch`, `Checkbox` and `RadioGroup` each give their node its reader and
    handler. A group's known state is the group's, never an option's.
  - A `RadioGroup` asks for the focus move on every change of its selection,
    revealing only for a key. A click or key changes its options through
    `Choose`; only `SetSelected` can be refused, as today.
  - `SelectOption(option, by)`, in `<K>/core/radio_select.*`, is what a click
    or key does to a group: the option goes on, the others off, and the focus
    move is asked for. `dispatch.cc` calls it for a click and the widget for an
    arrow key. It is never refused, so `SetSelected`, which can be, keeps its
    own path.
  - `DividerDrag`, pure: made with the press's place and the pane's width;
    `WidthAt(place, limits)` follows R14's rule.
  - `SplitView`'s private `Layers` holds the drag. Its `Apply()` ends it
    whenever the divider can't be dragged (collapsed, compact, disabled). A
    `cancel` only ends it. A release takes its width and ends the drag first.
    Then, as for any move that changes the width, `Divide` sets it, and copies
    of the sidebar's own watcher and of `OnSidebarWidth`'s handler run last, in
    that order. Nothing of the view is read after them, as a handler may
    destroy it (R15, R16).
- **Entry points:** the public headers.

### Timed check (`<D>/tests/speed/controls_speed.cc`, `Makefile`, `scripts/on-audit/audit.bash`)

- **Job:** Q1 and Q2. **Depends on:** the joined rig and `speed_support.h`, as
  `slider_speed.cc` does.
- **Interface:** the goals `_controls-speed-build` and `_controls-speed`, in
  the form of the slider's, and one `check 'controls speed'` row.
- **Entry points:** the two goals.

## Boundary types

| Boundary | Types | Converted in |
| --- | --- | --- |
| Worker to toolkit | `region`, `key`, `box-pointer` | `worker.cc` from `Interaction`'s effects; `dispatch.cc` to node events |
| Toolkit to worker | `set-switch`, `set-choice`, `set-divider`, `focus-field` | `window_model.cc`; `scene_tree.cc` |
| Toolkit core to widget | the pointer and key events a slider has; `Settle` | `dispatch.cc`, `widget_node.cc` |
| Widget to app | the public handlers, unchanged | `api/*.cc` |

1/256 units become `double` units in the toolkit's dispatch, as for a slider.

## Flows

- **Click (R6 to R10):** pointer or Space or label → `Interaction` → a kept
  `region` → `On(Region)` changes the record → `Settle()` → the handler →
  flush → `set-switch` or `set-choice` → the frame.
- **After a hang (R3, R9):** the same, with many messages in a read. Each
  changes the record; only the last settles; one flush sends the result.
- **Arrow key (R11, R12):** `key` with its focus → `BoxTakes` → the group →
  `NextOption` → the record and `MoveFocusWithin` → settle → `set-choice`s and
  `focus-field` in one commit → a frame with both.
- **Divider (R14 to R17):** press → `BoxPress` → `box-pointer` → `BoxPresses`
  → `DividerDrag` → the width → `set-divider` → the frame. Distances don't
  depend on the width on screen, so a late app reaches the same width.
- **Worker replaced (R5, R15):** the toolkit ends every press, then replays
  its records. The outbox of the old worker is gone with it. A core restart
  cancels the press through `ForgetPresses`.

## State and concurrency

One thread in each process; no locks.

| State | Owner |
| --- | --- |
| On, choice state, divider width and limits | the toolkit's node record; the worker has a copy to draw |
| Known state | `WidgetNode` |
| Which inputs wait | `FlipInputs`, for one turn |
| A divider's drag | `SplitView`'s `Layers` |
| Hover, pressed, the held press, the focus | the worker's `Interaction` |
| Kept inputs | the worker's outbox |

A handler may remove or destroy any control, or close the window. `FlipInputs`
and `Settle()` hold weakly and look again after each handler. A control taken
out of its window but still alive hears no more input, yet settles, as its
state did change (R9).

## Errors

- The worker refuses a `focus-field` whose `within` isn't in the window or
  doesn't hold `node`, as it refuses any bad message. The toolkit sends none:
  it drops the moves of nodes that left.
- A move that finds the focus elsewhere is not an error and does nothing.
- No flip, selection, drag or focus move it causes meets `kTooManyChanges`, so
  what the app reads is what is drawn. App sets fail as they do today.

## Dependencies

None new.

## Testing

- **Worker, native:** `test_scene_tree`, `test_interaction`,
  `test_window_scene`, `test_app_outbox` and `test_codecs` lose the old
  messages' cases and gain R6, R8, R11 to R14 and R17's.
- **Toolkit core:** `flip_inputs` (with a fake `NodeEvents`), `divider_drag` and
  `radio_step` have pure tests. Dispatch, settling and focus moves are tested
  over the fake platform, with a turn out of room and a handler that destroys
  its control among the cases.
- **Joined rig:** R2's four tests, R3, R5 and R9's acceptance. They hold the
  app's messages back and read the worker's frame before and after.
- **Images:** every reference is compared unchanged (R18).
- **Smoke:** only `step_settings_hung` and its reference change (R19).
- **Timed (Q1, Q2):** each click or drag is timed to the first frame actually
  drawn that looks different because of the state the app sent, not to the end
  of the switch's animation. The frame made at the commit draws nothing new,
  so it isn't it. Every fake-clock wait for that frame is added to the real
  time, so the worker's 16 ms pacing can't hide. Each press is held, and each
  click followed by a pause, until the looks it changed have settled.
- **Q2's window:** the split view is the window's content, its sidebar pane 200
  wide at first holding a `SidebarList` of 20 rows, its content pane a plain
  column of 20 labels that wrap onto a second line. One press holds for all 200
  drags, each 4 units on from the last, between widths of 180 and 300 and back.
- **Q3:** the public headers' diff holds comments only, and the exported names
  of the two builds are compared by hand once, as the audit may not grow.

`docs/architecture/gui.md` changes first, then the protocol with both its
sides, as neither works alone. The flip controls and the divider can follow
each other.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Protocol, Worker scene tree, Worker input |
| R2 | Testing (joined rig) |
| R3 | Worker input, Worker outbox, Toolkit dispatch |
| R4 | Toolkit widgets |
| R5 | Toolkit dispatch, Toolkit nodes |
| R6 | Protocol, Worker input, Toolkit dispatch |
| R7 | Toolkit dispatch |
| R8 | Worker outbox |
| R9 | Toolkit flip inputs, Toolkit nodes |
| R10 | Toolkit nodes |
| R11 | Worker input, Toolkit dispatch, Toolkit widgets |
| R12 | Protocol, Worker scene tree, Worker input, Toolkit nodes, Toolkit widgets |
| R13 | Worker input |
| R14 | Protocol, Worker input, Toolkit widgets |
| R15 | Worker input, Toolkit dispatch, Toolkit widgets |
| R16 | Toolkit widgets |
| R17 | Worker outbox |
| R18 | Testing |
| R19 | Testing (smoke) |
| R20 to R23 | Documents only: `gui.md`, record 0048, the pages and specs they name |
| Q1, Q2 | Timed check, Worker input, Toolkit dispatch |
| Q3 | Toolkit widgets, Toolkit nodes |

## Boundary rules

No gate rule or breach is added or changed.

- **The worker never changes a control's state:** no message could report it,
  and `SceneTrees` has no function for it. R2's tests fail if it comes back.
- **`node-kinds` stays at thirteen,** and `box-pointer-no-seen` still applies.
- **Only `interaction.*` uses `box_press.h`, and only `dispatch.*` and
  `toolkit_core.*` use `box_presses.h`** (`worker-box-press-home`,
  `toolkit-box-presses-home`). The check they share with a flip click lives
  outside `box_presses.h`, with the node state.
- **Nothing in the worker, the protocol or `scene/` says "slider",** comments
  included (`worker-no-slider`).
- **A node's own enabled setting** is read only where `own-enabled` and
  `toolkit-own-enabled` allow: new code asks for the enabled state in its
  window.
- **`core/` never includes `api/`,** and a public header includes only public
  ones (`toolkit-public-include`).

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2027-01-01 | Testing | The timed check stops at the first frame drawn that looks different because of the app's state | The frame made at the commit draws nothing new, and Q1 speaks of what is drawn |
| 2027-01-01 | Testing | Q2's window is written out: what its panes hold and how the divider is dragged | Q2 gives the window's size and what it holds, and the figure depends on the rest |
| 2027-01-01 | Approach | The decision record is 0048, not 0047 | master's 0047 is now the record about Files |
| 2027-01-01 | Toolkit widgets | `core/radio_select.*` is named | The design left out where a click's selection is made (rebuild-1 architecture-reviewer 1) |
