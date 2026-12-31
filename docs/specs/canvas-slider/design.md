# Design: canvas-slider

Paths: `<D>` is `src/services/org.solibre.display`, `<W>` is
`<D>/display-worker/core`, `<K>` is `src/libraries/org.solibre.toolkit`.

## Kind of software

Libraries (the libraries guide) for the toolkit, whose public API grows. The
display core and scene worker are OS components, and the demo a desktop app;
all three change only behind the boundaries they have.

## Approach

**No new node kind, and the worker never learns what a slider is.** Both
widgets are `box` nodes with three new generic properties: which buttons the
box takes, whether it is a control, and whether a child box carries the
control's focus ring. The worker sends a press, its drags and its release as a
new message, `box-pointer`. The toolkit, in the app, turns a slider's into a
value, and sends the new look back as ordinary box properties. Nothing moves
until it does (R1).

**The knob is placed by layout.** The toolkit sends the value's share as the
`grow` factors of the boxes either side of the knob, so it needs no size to
draw. Hover, pressed and disabled colors need no work: every node in a control
already draws in that control's state (`frame.cc`).

**A two-way view is a scroll node with two `Scroller`s,** as the grid has. A
large image is image pieces in one: ADR 0046.

Turned down:

- **A `slider` node kind:** the worker would hold a value (ADR 0032, 0039).
- **The worker moves the knob at once and the app corrects it:** the pattern
  of the switch and the divider, which the user has ruled out.
- **The app asks for each box's size to place the knob:** a round trip after
  each resize, and a wrong first frame. `box-pointer` carries the size.
- **Modifiers from the worker's own key tracking:** it sees no key pressed
  before the window had focus, nor any for an unfocused window (R6, R22).

### What to model each part on

| Part | Model on | Never on |
| --- | --- | --- |
| Widgets | `<K>/api/text_field.cc`, `text_area.cc`, `grid.cc`; `search_field.cc` for composing | `<K>/api/switch.cc`, `choice.cc`, `split_view.cc` |
| Toolkit events | `Dispatch::On(GridPointer)`, `GridTakes` and `grid_taken_`; `<K>/core/grid_input.*`, `grid_editor.*` | `Dispatch::On(Flipped/Chosen/Divided)`, `NodeState::Flip/Choose/Divide`, any use of `seen` |
| Worker input | `Interaction`'s grid and text presses, and their `Take...()` lists in `window_scene.*` | `Interaction::DragDivider`, `SelectsRadioOption`, the flips in `PressControl`; `Worker::SendFlips`, `SendDividers`; `SceneTrees::Flip/Choose/Divide` |
| Worker drawing | plain boxes | `ResolveSwitch`, `ResolveChoice`, `ResolveDivider` in `frame.cc` |
| Two-way scrolling | `GridView`'s `X()` and `Y()`, `ApplyGridBar` | the divider |

`<W>/focus.*` still moves the focus in the worker. The slider only joins its
list of controls; its logic is no example for new state.

## Components

### Protocol (`<D>/protocol/app.kdl`, `worker.kdl`)

- **Job:** the wire messages. **Depends on:** nothing.
- **Interface, `app.kdl` version 13:**
  - `box-pointer`, id 104, from the worker: `window`, `node`, `kind` (`press`,
    `drag`, `release`, `cancel`), `button`, `x` and `y` (`i32`, 1/256 unit from
    the box's top left, held within R7's range), `width` and `height` of the
    box as shown (1/256 unit), `modifiers`, `time` (ms). No `seen`.
  - `set-box` gains `pointer-buttons` (bits left 1, right 2, middle 4; 0
    takes none), `keep-drags` (`newest` or `every`, for the outbox),
    `focusable` and `takes-ring`.
  - `set-scroll` gains `axes` (`vertical` or `both`) and `keep-center`.
  - `set-surface`'s `pixels` becomes optional: absent keeps those held.
  - An item's `x`, `y`, sizes, minimums and maximums go to 32,768. `grow` goes
    to 65,535; the public `SetGrow` keeps 1,000.
- **Interface, `worker.kdl` version 13:** `pointer` and `scroll` gain
  `modifiers` (`u8`, the bits `key` uses). No new message.
- **Merged with `steadier-speed-checks`,** which was in master first, with
  version 12 and ids 54 and 55. This branch is rebased on it and goes to
  version 13: `worker.kdl` holds both its messages and this task's
  `modifiers` fields, and `box-pointer` keeps `app.kdl`'s id 104.
- **Entry points:** the generated `protocol/app.h` and `protocol/worker.h`.

### Scene rules (`<D>/scene/`)

- **Job:** limits and tree rules the toolkit and worker share.
  **Depends on:** nothing new.
- **Interface:** the role `slider`;
  `CheckPointerBox(under_button, pointer_buttons, focusable)`, which breaks
  `kControlUnderButton`. The worker calls it at `set-box`; the toolkit when a
  subtree joins, looking at every ancestor (R11, R19).
  `KeepsPixels(held, next)`, over two pixel sizes, `held` being none for a
  surface without pixels: whether a `set-surface` may leave its pixels out.
  The worker refuses one that may not, and `PushSurface` asks it before leaving
  any out (R26).
- **Entry points:** `scene/limits.h`, `scene/rules.h`.

### Display core (`<D>/display-core/core/`)

- **Job here:** stamp each pointer and scroll event with the held modifiers.
- **Depends on:** as today.
- **Interface:** `Shortcuts::HeldModifiers()`, which `AppSessions` exposes;
  `InputRouter::Route` takes the bits and puts them in both messages. The
  worker's existing `region`, `text-pointer` and `grid-pointer` keep their own.
- **Entry points:** as today.

### Worker input (`<W>/box_press.*` new; `interaction.*`, `focus.*`, `window_scene.*`, `worker.*`)

- **Job:** follow a window's one box press and report it. **Depends on:** the
  frame and scene tree.
- **Interface:** `BoxPress`, pure: `Press(node, button)`, `Drag`, `Release`,
  `End`, giving a `box-pointer` in box units from the frame shown.
  - A press goes first to a scroll bar's band, then to the innermost control or
    pointer-taking box. If that is disabled, or doesn't take the button,
    nothing hears it (R5, R11, R14).
  - While it holds, other buttons do nothing (R8) and the box keeps its pressed
    look, wherever the pointer is (R19).
  - `Retain`, run on each commit, ends it with `cancel` when the box was
    disabled, hidden or removed.
  - A new core channel loses the releases due, so showing a window again ends
    its box press with `cancel`, ends a press on a bar, divider, button or
    text with no click, and counts no button held (`ForgetPresses`).
  - `focus.cc` and `frame.cc`'s `IsControl` count a `focusable` box as a
    control. The ring goes round the child with `takes-ring` (R17).
  - `WindowScene::TakeBoxPointers()` gives the messages to `Worker`.
- **Entry points:** `window_scene.h`. Only `Interaction` drives `BoxPress`.

### Worker outbox (`<W>/app_outbox.*`)

- **Job here:** R3's and R10's rules. **Depends on:** the protocol.
- **Interface:** `Send` as today, told a `box-pointer`'s `keep-drags`. It
  remembers per window whether the current press was sent, kept or dropped:
  that decides its drags, and its release or `cancel`. `every` drags have a
  count of their own. `DropWindow(window)` drops a closed window's.
- **Entry points:** `app_outbox.h`.

### Worker scrolling (`<W>/scroller.*`, `layout.*`, `frame.*`, `window_scene.*`)

- **Job:** scroll a two-way view and keep its center. **Depends on:** as today.
- **Interface:**
  - `window_scene` holds a `Scroller` for each axis of a two-way view, and one
    way to visit a node's scrollers, so glides, bars, deadlines, `ScrollTo` and
    reveals handle both without a second copy.
  - `Layout` gives a two-way view's content its own width as well as height,
    each at least the view's (R20). `frame.cc` offsets children on both axes.
  - What a scroll shows is held per axis. `ScrollShown` has one struct used
    twice: offset, indicator, bar, and thumb hover and press. `ResolvedNode`
    has another used twice: band, thumb, indicator and their colors. It
    replaces `band`, `thumb`, `band_x` and `thumb_x`, for grids too, whose look
    stays. `Interaction::ThumbHovered` names the axis. So one axis's scroll or
    hover never shows or lights the other's bar (R21).
  - `Scroller::KeepCenter(node_height, content_height)` takes the new extent,
    as `SetExtent` does, ends any glide, ease, thumb drag or held page and
    sets R23's offset. `UpdateScrollers` calls it when a commit changed the
    content's size, before `ScrollTo` requests are applied, so the first frame
    has it and `ScrollTo` wins. A window resize alone doesn't call it.
  - `ScrollTarget` gives a Shift+wheel notch to the innermost two-way view or
    grid that can move across (R22), from the event's own modifiers.
- **Entry points:** `scroller.h`, `window_scene.h`.

### Slider model (`<K>/core/slider_model.*`, new)

- **Job:** every rule about a slider's value. Pure. **Depends on:** nothing.
- **Interface:** `SliderModel::Make`, `SetRange`, `SetStep`, `SetValue`
  (R12); `Value()`, `Share()`; `Press`, `Drag` and `Release` with a place and
  length along the slider, keeping the grab offset (R14, R15); `Cancel`, which
  drops the grab and leaves the value (R18); `Key(keysym)` (R16). Each input
  says whether the value changed. The model also keeps the place pressed and
  the value there: a drag or release at that place gives exactly that value,
  so rounding never counts as a change (R13). An accepted `SetRange`, `SetStep`
  or `SetValue` drops that place and value but not the grab, so later drags and
  the release work the value out from their place under the new rules (R12).
- **Entry points:** `slider_model.h`.

### Toolkit pointer events (`<K>/core/box_presses.*` new; `dispatch.*`, `events.h`, `widget_node.*`, `toolkit_core.*`)

- **Job:** give each box its pointer events, with one end for each press.
  **Depends on:** the protocol, node state.
- **Interface:** `NodeEvents::Pointer(const BoxPointer &)`, and
  `WidgetNode::OnPointer`. `BoxPresses` holds each window's one press;
  `ToolkitCore` owns it and `Dispatch` feeds it.
  - An event with no tracked press, or a press on a box the app has since
    disabled or removed, is dropped.
  - A press names its box by window and id, to match events, and by a weak
    reference, to call it. The reference is to a life token its `WidgetNode`
    owns, so it is empty once the node is destroyed. Nothing keeps a bare
    pointer.
  - `WindowModel::Leave` tells `WindowEvents::BoxLeft(id)` of each box that
    takes presses, beside `FieldLeft`; `WindowNode` passes it to `BoxPresses`,
    which marks that press lost. It stays lost if the box joins a window again
    in the same turn, under a new id.
  - `ToolkitCore::Turn` runs `EndLost()` after the turn's callbacks and before
    `EndTurn`, until no press is lost. It ends each press that is marked, or
    whose box is now disabled, hidden or in a closing window: a live box gets
    its `kCancel`, a destroyed one nothing. A new press in a window ends a lost
    one there first. `OnSession` ends them all (R9, R18).
  - The worker's `cancel` covers the one case the app can't see: a box
    disabled and enabled again while its press was on the way.
  - `Dispatch::BoxTakes(key)`, beside `GridTakes`, gives a press or repeat to
    the focused `focusable` box, if enabled, through `NodeEvents::BoxKey`. When
    the box takes it, it ends the typing runs as a grid's key does, and
    `Dispatch` keeps the keysym in `box_taken_`, so its release is taken too,
    wherever the focus is by then (R16). `SetFocusKeyTaker` and the widgets
    that use it, such as `Select` and `SidebarList`, don't change.
- **Entry points:** `events.h`, `toolkit_core.h`.

### Toolkit node state (`<K>/core/node_state.*`, `window_model.*`, `edits.*`, `looks.*`)

- **Job here:** the new properties, their messages and the slider's looks.
  **Depends on:** scene rules, protocol.
- **Interface:** a box's presses, focus and ring are its look's properties,
  given when it is made; `edit::SetScrollsBoth`, `SetKeepsCenter` and
  `SetGrowShares`, which sets all of a slider's shares or none (R12). `PushSurface` sends pixels
  only to a worker that hasn't these ones: a new node, a replay, or new pixels
  (R26).
- **Entry points:** as today.

### Widgets (`<K>/include/solibre/toolkit/{pointer_area,slider,scroll_view}.h`, `<K>/api/`)

- **Job:** the public calls of the spec's Interfaces. **Depends on:** toolkit
  core, `api/parts.h`.
- **Interface:** as the spec gives it. `ScrollView` gains calls and no member:
  its settings live in its node (Q3).
  - `PointerArea` is one box: every button, `every` drag, not focusable.
  - `Slider` is a focusable box, role `slider`, left button, `newest` drag. It
    holds the track's two boxes, `slider.fill` and `slider.track`, and over them
    a row (a column when vertical) of space, knob, space. The track is inset by
    half a knob at each end, so both divide the same length by the same factors
    and the fill ends at the knob's center. The knob takes the ring and never
    shrinks. Its parts are private, like `SearchField`'s.
  - `SetFocusRing`, `SetLabel` and label linking act on the outer box.
- **Entry points:** the three headers. `toolkit.map`'s pattern exports them.

### Theme (`<D>/drawing/roles.h`, `<D>/themes/solibre.kdl`)

- **Job:** R19's roles, last in the list. **Depends on:** nothing.
- **Interface:** the role names. **Entry points:** `roles.h`.

### Demo (`src/applications/org.solibre.demo/`)

- **Job:** R27 to R29. **Depends on:** the public toolkit only.
- **Interface:** `core/pages.cc` gains the two sections; `core/picture.*`, new
  and pure, holds the 320 × 200 picture: `Line(from, to)` gives the pieces it
  changed, and `PixelAt(x, y, zoom)` the picture pixel.
- **The border:** `pages/pointer_section.cc` puts the view in a column with a
  padding of 1 unit and a border of 1, so the border lies outside the view and
  the area's places need no offset.
- **Entry points:** as today; `picture.h` for its tests.

## Boundary types

- **Places:** device pixels in the worker become 1/256 units from the box in
  `BoxPress`; `WidgetNode` turns them into `double` units. Only `PointerArea`
  and `Slider` see those.
- **Values:** a slider's `double` never leaves the app. `Share()` becomes two
  `u16` `grow` factors adding up to 65,535 in `api/slider.cc`.
- **Modifiers:** bits on both wires; `Modifiers` from `Dispatch` on.
- **Pixels:** as today, a sealed memfd, copied by the worker.

## Flows

1. **Slider drag (R1, R13, R14, Q1):** core `pointer` → `Interaction` →
   `BoxPress` → outbox → `Dispatch` → `BoxPresses` → `SliderModel::Drag` →
   when the value changed, new `grow` factors, then `OnChanged` → the turn's
   commit → the worker's next frame. The factors sent are those of the value
   after `OnChanged`, so R13's `SetValue` wins.
2. **Slider key (R16):** worker `key` with its focus → `Dispatch::BoxTakes` →
   `SliderModel::Key` → as 1.
3. **Pointer area (R5 to R9):** as 1 to `BoxPresses`, then `OnPointer`.
4. **Zoom (R23, R26):** the app resizes the box and its pieces in one turn →
   one commit of sizes, no pixels → layout → `KeepCenter` → one frame. More
   than 4,096 changes in a turn are split into two commits, as today, and then
   only the last frame is right; 256 pieces are far below that.
5. **Drawing on a piece (R26, R28):** `SetPixels` on the pieces the line
   crossed → one `set-surface` with pixels for each.
6. **Shift+wheel (R22):** core `scroll` with modifiers → `ScrollTarget` →
   the view's or grid's across `Scroller`.

## State and concurrency

One thread in each process, as today.

| State | Owner |
| --- | --- |
| A slider's value, range, step and grab | `SliderModel`, in the app |
| Whether a press awaits its end, or is lost | `BoxPresses`, in the app |
| Keys a focused box took and whose release is due | `Dispatch`'s `box_taken_`, in the app |
| Which box draws as pressed, and where its events go | `BoxPress`, in the worker, for drawing and forwarding only |
| Scroll offsets, on both axes | `Scroller`, in the worker |
| Held modifiers | `Shortcuts`, in the display core |
| Which pixels the worker has | the node's record in `WindowModel`; reset by a replay |

A handler may destroy its own widget or window. `Dispatch` finds the node
again by id after each callback, as it does for fields. A press outlives its
box's id, so `BoxPresses` uses its weak reference instead.

## Errors

- The setters give `std::expected`, with `kOutOfRange` or a scene rule's error,
  and change nothing when refused (R12, R24).
- The worker refuses a message that breaks a rule and closes the connection,
  as today. That includes a `set-surface` with no pixels that `KeepsPixels`
  refuses: the surface holds none, or its pixel size differs.
- A `box-pointer` for a node the app no longer has is dropped: it is a race,
  not an error. The one press it can't tell apart is one already on its way
  when the app removes its box and gives the id to a new one, which hears it.

## Dependencies

No new ones. The timed checks and the smoke rows use helpers of
`steadier-speed-checks`, which this branch is rebased on. Its helpers are
reused, never copied. One that doesn't fit is changed there, not doubled
here.

## Testing

- **R2:** `test_box_press.cc` and `test_window_scene.cc` send a press, drag,
  release and key to a slider-shaped tree and a pointer area. They check the
  messages out, that the frame is unchanged, and that it changes only after
  the app's `set-box`. A loopback test does it with the real `Slider` and
  `PointerArea`, holding the app's turn back.
- **Pure parts** (`SliderModel`, `BoxPresses`, `BoxPress`, `Scroller`, the
  outbox, the demo's `picture`): unit tests, with R12's and R23's acceptance
  cases, every cause in R9 and the counts at and past 1,024. `SliderModel`'s
  call each setter in mid-drag, then release at the place pressed: the value
  is an allowed one.
- **R9, with real widgets:** an area removed during its press and kept gets one
  `kCancel`; removed and destroyed, nothing; removed and added again in one
  turn, one `kCancel`.
- **R16:** a key a slider took, released after the focus moved, doesn't reach
  `OnKey`; the existing key takers' tests pass unchanged.
- **R21:** scrolling or hovering one axis leaves the other's bar as it was.
- **Protocol:** `test_codecs.cc` covers `box-pointer` and each changed message,
  and `make update-fuzz-seeds` rewrites the seeds in the commit that changes a
  schema.
- **R6, R22:** router tests with a modifier held before the press gave focus.
- **R25:** `test_worker_render.cc` draws four pieces of distinct pixels at
  each zoom and scale and compares every device pixel with its source pixel.
- **R26:** a toolkit test counts the pixels sent on a zoom (none) and on one
  piece's change (one); a sandboxed worker test shows and zooms all 256.
- **Anything that depends on time** (glides, eases, bars that fade, deadlines):
  the test passes the time in, or uses `FakeClock` and its `Sleeps()`. It never
  sleeps, nor waits by the wall clock. A test of a busy or hung app holds the
  app's turn back instead of waiting.
- **R30:** reference cases beside the worker's.
- **R35:** rows in `boot-smoke-test-qemu.sh` just before `hung quit`, which
  ends the demo, so that no later reference shows what they changed. A row waits
  only where what it does next needs a changed layout, and then for the box it
  needs to show on screen as its reference has it: the window record, rewritten
  once a second, is too slow to wait on within R35's time. A drag is its press
  and then, with no wait, one command holding both the move to its end and the
  release: the tablet merges an unread report into the next with the same
  buttons, so a move sent alone could take the place of an unread press. A
  screen match after them is the check. Each row ends with a screen match after
  its last click, which waits for the row it closed. Neither row stops the app,
  but `hung quit`, which follows them, does, so no click of theirs may still be
  unread (steadier-speed-checks R13). The pointer area row checks its line and
  caption before that click, not after: that match shows the release was read,
  and the click's move, read with an unread release, would draw the line on to
  the sidebar. A step that has to stop the app settles
  it first, with `smoke::settle` or `smoke::demo_signal STOP`.
- **Q1, Q2:** two programs in `<D>/tests/speed/`, of the test kind
  `display-speed`, never a gate unit test:
  - `slider_speed.cc`, on the loopback as `text_app_speed.cc` is, with the
    goals `_slider-speed-build` and `_slider-speed`;
  - `image_pieces_speed.cc`, on the worker's core as `text_area_speed.cc` is,
    with `_image-pieces-speed-build` and `_image-pieces-speed`. It gives a
    figure for each zoom.

  Each times with `speed::Repeat`, every run from a fresh rig or session, and
  reports with `speed::ReportRuns` and `speed::ReportFigure`. It names only its
  target, `kSliderDragTargetMs` or `kImagePiecesTargetMs`, 16.7; the limit is
  the shared `FailingLimit`'s. `audit.bash` gains the checks `slider speed` and
  `image pieces speed`, each through `build_for_timing` and `timed_run`, which
  bring the quiet wait and the one retry.
- **Q3:** checked once, at the last batch: the demo built at 12fe01f4 runs with
  the new library, and `nm -DC` of the two libraries shows no name lost. The
  headers' diff shows no member or virtual added to an existing class.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Protocol; Worker input; Slider model; Boundary rules |
| R2 | Worker input; Widgets; Testing |
| R3, R10 | Worker outbox |
| R4 | Widgets |
| R5, R7, R8 | Worker input |
| R6 | Display core; Protocol; Worker input |
| R9 | Toolkit pointer events; Worker input |
| R11 | Worker input; Scene rules |
| R12 | Slider model; Widgets |
| R13 | Slider model; Widgets (flow 1) |
| R14, R15 | Slider model; Worker input; Widgets |
| R16 | Slider model; Toolkit pointer events |
| R17 | Worker input; Widgets |
| R18 | Worker input; Toolkit pointer events |
| R19 | Widgets; Theme; Scene rules |
| R20, R21 | Worker scrolling; Toolkit node state; Widgets |
| R22 | Display core; Worker scrolling |
| R23 | Worker scrolling; Widgets |
| R24 | Protocol; Scene rules; Toolkit node state |
| R25 | Worker scrolling (`frame.*`); the renderer, whose scaling loop in `cpu_renderer.cc` may be made faster with the same pixels drawn |
| R26 | Protocol; Scene rules; Toolkit node state |
| R27, R28, R29 | Demo |
| R30, R35 | Testing; Demo |
| R31, R32, R33 | the documents they name |
| R34 | ADR 0046 |
| Q1 | flow 1; Testing |
| Q2 | Worker scrolling; the renderer; Testing |
| Q3 | Widgets; Testing |

## Boundary rules

Existing rules of `check-lines.sh` already hold most of it: `node-kinds` stays
at thirteen, `toolkit-escape` and `toolkit-public-include` cover the new
toolkit files, `program-core-include` the worker's, and `app-include` the
demo. New ones, each with a breach in `scripts/breaches/`:

- **`worker-no-slider`:** no file of `<D>/display-worker/`, `<D>/protocol/` or
  `<D>/scene/` holds the word `slider`, in any case, but the role in
  `scene/rules.cc`. The worker's tests may name it.
- **`box-pointer-no-seen`:** the `box-pointer` message in `app.kdl` has no
  field `seen` or `value`.
- **`slider-value-home`:** in the toolkit, only `api/slider.cc`,
  `core/slider_model.*` and the tests include `slider_model.h`.
- **`worker-box-press-home`:** in the worker, only `<W>/box_press.*`,
  `<W>/interaction.*` and the tests include `box_press.h`.
- **`toolkit-box-presses-home`:** in the toolkit, only `core/box_presses.*`,
  `core/dispatch.*`, `core/toolkit_core.*` and the tests include
  `box_presses.h`.

A convention, with no check and no breach: outside each component, code uses
only its entry points, and the component's own tests may use its other headers,
as the worker's and toolkit's do today.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | Testing; Dependencies | The timed checks use `steadier-speed-checks`' helpers and limit, and wait for its merge; smoke rows wait with its helpers, and no test sleeps | The user decided that speed tests must not flake |
| 2026-12-31 | Protocol | Says how this branch rebases onto `steadier-speed-checks`, keeping version 13 | The branch takes 13 before 12 is in master |
| 2026-12-31 | Traceability | R25's row lets the scaling loop be made faster, drawing the same pixels | It called the renderer unchanged, while Q2 may need the loop faster |
| 2026-12-31 | Worker input | A new core channel ends the box press and forgets the held buttons | R9: the release never arrives after a core restart |
| 2026-12-31 | Scene rules; Toolkit node state | `CheckPointerBox` decides from the buttons and the focus, for both sides; the three edits only tests used are gone, and `Button::Place` is named no more | rebuild-1: the toolkit and worker barred different boxes from a button; `Button::Place` needs no check of its own |
| 2026-12-31 | Scene rules | `kMaxLengthUnits` is gone | rebuild-1 architecture-reviewer 5: only a test read it; the schema's bounds are the limit |
| 2026-12-31 | Errors | Names the press on a reused node id, which the new box hears | rebuild-1 bug-reviewer 6: telling it apart needs a protocol change, left for later |
| 2026-12-31 | Worker input | A new core channel ends every press, not the box press alone | rebuild-2 bug-reviewer 1 |
| 2026-12-31 | Testing | The smoke rows run just before `hung quit`, not after `demo search` | `demo overlay` needs the search and page as they were; rebuild-4 spec-reviewer 2, project-docs-reviewer 3 |
| 2026-12-31 | Testing | The smoke rows wait on the screen, not on the window record, and a drag waits for nothing between its parts | The rows took 13 to 14 s against R35's 5: the record is rewritten once a second |
| 2026-12-31 | Testing | Each smoke row ends with a screen match after its last click, on the row it closed | `hung quit` stops the demo, so no click may be left unread (steadier-speed-checks R13); rebuild-5 project-docs-reviewer 1, spec-reviewer 1 |
| 2026-12-31 | Testing | A drag sends the move to its end and the release in one command | The tablet could merge an unread press into the move to the end, so that no drag was seen; rebuild-6 bug-reviewer 1, 2 |
