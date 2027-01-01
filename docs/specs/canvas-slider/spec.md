# Spec: canvas-slider

## Summary

`org.solibre.toolkit` gains a **pointer area**, which reports presses, drags
and releases to the app, and a **slider**, which picks a number from a
range. `ScrollView` learns to scroll both ways and to keep its center while
its content is zoomed, so an app can show a large image made of image
pieces. The demo app shows all of it. Image Editor will build its canvas from
these parts; no canvas widget is added.

## Scope

**In scope:**

- `PointerArea`, `Slider` (horizontal and vertical), and `ScrollView`'s
  two-way scrolling and center keeping.
- Shift+wheel scrolling across, in two-way views and grids.
- The larger widget size limit a zoomed image needs.
- What the app and worker interfaces, the display core and the scene worker
  need for these.
- The demo's sections, tests, reference images, docs, `Now:` lines and a
  decision record.

**Out of scope:**

- Image Editor and its tools; `tool-controls`; `color-widgets`.
- Tick marks, a cursor shape per pointer area, trackpad pinch zoom, and
  pointer moves with no button held (A2 to A5).
- Moving `Switch`, `Checkbox`, `RadioGroup`, the split view's divider or
  keyboard focus to the app.
  Now: controls-state-in-app-part-1 R1: the state of `Switch`, `Checkbox`,
  `RadioGroup` and the divider's width are the app's; keyboard focus stays the
  worker's.
- Scrolling a view by itself while a drag is held outside it.

Now: slider-follow-ups R1: a slider can have tick marks, so they are no longer
out of scope.

## Definitions

Slider, Pointer area, Linked label, Grid and Focus indicator are the
glossary's.

- **Worker:** the scene worker.
- **Image piece:** one `Image` of several placed edge to edge to show one
  picture.
- **Two-way view:** a `ScrollView` set to `ScrollAxes::kBoth` (R20).
- **Allowed values:** with no step, every number from the minimum to the
  maximum. With a step, the minimum plus each whole multiple of the step
  that isn't above the maximum, and the maximum itself.
- **Nearest allowed value:** the allowed value closest to a number, the
  higher of two equally close; the minimum or maximum for a number outside
  the range.

Now: slider-follow-ups R31 (Allowed values, Nearest allowed value): while a
slider is locked to its tick marks, its allowed values are the marks' values.

## Requirements

### The app holds every value

- **R1:** The worker holds no value of a slider or a pointer area. It draws
  what the app last sent, forwards presses, drags, releases and keys, and
  decides no value. It may keep state that only affects drawing: hover and
  pressed looks, and scroll places. No message from the worker reports a
  slider's value, and none of the new messages carries a `seen` serial.
- **R2:** A test for the slider shows that a press, a drag and a key each
  reach the app, and that the worker's frame shows the old value until the
  app sends the new one. A test for the pointer area shows that a press, a
  drag and a release each reach the app, and that the worker's frame doesn't
  change until the app sends a change.
- **R3:** While the app hangs, its sliders don't move. Once it answers, the
  input kept for it is applied in order. What is kept while the app's
  connection can't take messages follows file-tracking R46:
  - A slider's presses, releases and keys count in R46's 1,024 inputs, with
    those of fields, areas and grids; its drags do too, those in a row kept as
    the newest alone.
  - A pointer area's presses and releases count in the same 1,024; its drags
    are counted apart (R10).
  - When a slider's or pointer area's press was sent or kept, its release, or
    the message that ends it without one, is always kept, even past the
    1,024. When its press was dropped, so are its drags and release.

  Now: controls-state-in-app-part-1 R8, R17: clicks on flip controls count in
  the same 1,024, and a divider's presses, drags and releases are kept as a
  slider's are.

### Pointer area

- **R4:** A `PointerArea` holds one widget or none, set with `SetContent`,
  and is as large as its content unless given a size. It draws nothing of
  its own. Its accessibility role is `group`, as a box's.
- **R5:** A press of the left, right or middle button on an enabled pointer
  area, or on anything in it that isn't a control or a linked label, calls
  `OnPointer` with `kPress` when no other button is held (R8). Each move while that button is held gives `kDrag`, and its
  release gives `kRelease`. Moves with no button held give nothing. With one
  area inside another, only the innermost under the press hears it; when that
  one is disabled, none does.
- **R6:** Each event carries the button, the place, the modifier keys and
  the time:
  - The place is in logical units from the area's top left, to 1/256 unit.
    It counts scrolling: the same point of the content gives the same place
    wherever the view is scrolled. It is measured against the layout shown
    when the event reached the worker.
  - The modifiers are those of Super, Shift, Alt and Ctrl held at the event,
    including one already held when the press gave the window keyboard focus.
  - The time is the input event's own, in milliseconds, on the clock that
    key events use.
- **R7:** A drag goes on outside the area, its view and its window until the
  button is released. Places outside the area are given as they are, so they
  can be negative or past its size, each axis held within ±1,048,576 units.
- **R8:** One button at a time: while a press on an area holds, presses and
  releases of other buttons give nothing. A press on an area begins only when
  no other button is held in its window, wherever that one was pressed, so
  after a `kCancel` none begins until every button is up, except after the
  display's core restarts or the worker is replaced, when no button counts as
  held.
- **R9:** Every `kPress` the app gets is followed by exactly one `kRelease` or
  `kCancel`. `kCancel`, at the last place given, comes when the press ends
  without a release: the area is disabled, hidden or taken out of its window,
  its window closes, its worker is replaced, or the display's core restarts,
  which loses the release. After a core restart, a press on a scroll bar, a
  divider, a button or text ends too, and clicks nothing, whether a pointer
  button holds it or Space or Enter does. An area that is destroyed calls
  nothing more.
- **R10:** While the app's connection can't take messages, the worker keeps
  an area's events in order, with up to 1,024 `kDrag`s for the connection,
  counted apart from R3's 1,024 inputs; a further one replaces the newest kept
  of its press, or is dropped when none of its press is kept. So kept drags
  never cause a press, a release or a key to be dropped. Events kept for a
  window that has closed are dropped.
- **R11:** A pointer area takes no keyboard focus, and a press on it moves
  none. A press in a scroll bar's band goes to the bar (toolkit-demo R73). A
  control inside an area takes its own presses, of any button, and so does a
  linked label (toolkit-polish R17); the area hears nothing of them. A disabled area reports nothing. An area under a
  button is refused with `kControlUnderButton`.

### Slider

- **R12:** `Slider::Make(minimum, maximum, value, orientation)` makes a
  slider. It gives `kOutOfRange` when a number isn't finite, the minimum
  isn't below the maximum, or the value is outside them.
  - `SetStep(step)` sets the step, or removes it with none. It gives
    `kOutOfRange` for a step that isn't finite, isn't above 0, or is above
    the maximum less the minimum, and for the smallest double above 0, whose
    half is 0.
  - `SetRange(minimum, maximum)` gives `kOutOfRange` only when a number isn't
    finite, the minimum isn't below the maximum, or the range is smaller than
    the step. A value outside the new range isn't refused: it moves.
  - `SetValue(value)` gives `kOutOfRange` for a value outside the range or
    not finite.

  A refused call changes nothing. After each accepted one, the value is the
  nearest allowed value.

  Acceptance: a slider at 40 of 0 to 100 is at 50 after `SetRange(50, 100)`,
  and `OnChanged` doesn't run (R13).
  Now: slider-follow-ups R33: locking, unlocking and changing the tick marks
  of a locked slider move the value to the nearest allowed one too.
- **R13:** `OnChanged(value)` runs once for each change the user makes to
  the value, `Value()` already giving the new one. It doesn't run when a
  press, drag or key leaves the value as it was, nor for the app's own
  calls. A value the handler sets with `SetValue` is the one drawn.
- **R14:** A left press on the knob drags it: the point pressed stays under
  the pointer, as far as the track and the step allow. A left press anywhere
  else in the slider's box moves the knob's center to the pointer at once and
  starts the same drag. The value is always the nearest allowed value to
  that place. The drag goes on outside the slider until the release, whose
  place counts as a last drag, and the value stays at an end while the
  pointer is past it. Other buttons do nothing.
  Now: slider-follow-ups R34: a locked slider's knob jumps from mark to mark.
- **R15:** The minimum is at the left of a horizontal slider and at the
  bottom of a vertical one. The knob's center is at the value's share of the
  track, which is the slider's length less the knob's. A slider no longer
  than its knob draws the knob centered in its box, and a press or drag leaves
  its value as it is; keys still change it.
- **R16:** With a slider focused and no modifier held, these keys set the
  value, in either orientation, each repeat of a held key acting again:
  - Left and Down lower it, Right and Up raise it, by the small amount.
  - Page Down lowers it and Page Up raises it, by the large amount.
  - Home sets the minimum, End the maximum.

  The small amount is the step, or 1% of the range with no step. The large
  amount is 10% of the range, or the step when that is more. The result is
  the nearest allowed value, so a change past an end stops there. These keys
  don't reach the window's `OnKey`, even at an end. With a modifier held,
  they do and the slider ignores them.
  Now: slider-follow-ups R34: on a locked slider these keys go from mark to
  mark.
- **R17:** An enabled slider is a Tab stop. A press on it doesn't move the
  focus, as on a button (toolkit-demo R22), so its focus ring shows only
  when the focus came by the keyboard or a linked label. The ring is the
  toolkit's ordinary one, around the knob, and follows `SetFocusRing`.
- **R18:** A disabled slider draws in its disabled colors and takes no
  press, key or focus. Disabling or hiding a slider ends a drag of it, which
  keeps the value it had.
- **R19:** A slider draws a track 4 units thick with rounded ends, centered
  across its box, filled from the minimum to the knob's center, and over it a
  round knob 16 units across with a 1-unit border, which keeps it visible on
  a white window. An `auto` size is 160 units along the slider and 24 across.
  It has the accessibility role `slider`, and its name comes from its linked
  labels or `SetLabel` (toolkit-polish R18). A slider under a button is
  refused with `kControlUnderButton`.

  Its colors are these new theme roles, each given an existing token. Every
  one must appear in a theme (`missing role`), reported last in this order. A
  part with no hover or pressed role keeps its normal color; hover and pressed
  apply to the whole slider, pressed for as long as a drag holds.

  | Part | Normal | `.hover` | `.pressed` | `.disabled` |
  | --- | --- | --- | --- | --- |
  | `slider.track`, the unfilled part | `line` | none | none | `line-disabled` |
  | `slider.fill`, the filled part | `accent` | `accent-hover` | `accent-press` | `accent-disabled` |
  | `slider.knob` | `on-accent` | none | none | `panel` |
  | `slider.knob.border` | `ink-soft` | `accent-hover` | `accent-press` | `ink-disabled` |

  `slider.track.disabled` and `slider.fill.disabled` have no border, so they
  are shape fills (toolkit-polish-2, Definitions): that spec's contrast test
  (its R12) also checks that each has at least 1.4 : 1 against `win-bg`, in
  both variants.
  Now: slider-follow-ups R12 and R14: a slider with tick marks has an `auto`
  thickness of its own, which R12 gives, and its marks have the theme roles of
  R14.

### Scrolling both ways

- **R20:** `ScrollView::SetAxes(ScrollAxes::kBoth)` lets a view scroll
  across as well as down. The default, `kVertical`, lays out, scrolls and
  draws as today. In a two-way view the content is laid out at its own width
  and height, and at least as large as the view on each axis, so an app can
  center a smaller picture in it. A view set back to `kVertical` returns to
  offset 0 across. `SetAxes` and `SetKeepsCenter` (R23) fail only with the
  errors any widget setter gives, such as `kTooManyChanges`.
- **R21:** A two-way view scrolls each axis by the rules a view scrolls down
  by today: wheel, touchpad, glide, indicator, scroll bar, thumb and track
  (toolkit-demo R38 to R41, R72 to R75), with a horizontal bar along its
  bottom edge. An axis whose content fits has no bar. When both axes have
  one, each bar stops short of the corner square where they would meet, which
  belongs to neither, and each indicator stops short of it too. A touchpad scroll moves both axes at once. `ScrollTo`
  and a focus move scroll both axes; `ScrollTo` also puts the widget's left
  edge at the view's left, or as far as the content's end allows. Both axes
  scroll while the app hangs.
- **R22:** With Shift held, a wheel notch that is only vertical scrolls the
  innermost two-way view or grid under the pointer that can move that way
  across: down goes right, up goes left. Such an event never scrolls anything
  down or up while a two-way view or grid is under the pointer; with none
  there, it scrolls as without Shift. It works whichever window has keyboard
  focus. Shift changes nothing for touchpad scrolling, nor for a wheel event
  that already scrolls across.

### Zoom

- **R23:** An app zooms by resizing its content. With
  `ScrollView::SetKeepsCenter(true)`, a commit that changes the content's
  size keeps the point at the view's center there: on each axis, the point
  at a share *s* of the old content is at the same share of the new. The
  offset is then held within the content. The app isn't told the offset.
  - The first frame with the new size already has the new offset.
  - A glide, an eased scroll, a thumb drag or a page held in the track under
    way ends there.
  - A commit that also resizes the view moves the point at the old view's
    center to the new view's center.
  - A commit and a window resize that both come before one frame are treated
    the same way, from the last frame's sizes to the new frame's. A window
    resize alone changes nothing.
  - A `ScrollTo` in the same turn wins.
  - The default is off: the offset stays as it is, as today.

  Acceptance: a 400 × 300 view of an 800 × 600 content at offset (200, 150)
  has offset (600, 450) once the content is 1,600 × 1,200, and (200, 150)
  again when it goes back.
- **R24:** A widget's position, width, height, minimum and maximum may be 0
  to 32,768 units, where they were 0 to 8,192, so a 4,096-pixel image fits
  at 800%. One unit more gives `kOutOfRange`. A window's limits, an
  `Image`'s 2,048 pixels a side and `SetOffset`'s range are unchanged.
- **R25:** An `Image` shown larger than its pixels draws each device pixel
  from the one source pixel at its place, with no smoothing, as the renderer
  does today. Image pieces placed edge to edge show no gap, overlap or seam. A
  test pins both at zooms of 100, 200, 400 and 800% and at scales 1 and 2.
- **R26:** Changing one image piece's pixels sends no other piece's pixels. A
  window can show 4,096 × 4,096 pixels as 256 image pieces of 256 × 256, at
  each of R25's zooms, and zoom among them without a refused call.

### Demo

- **R27:** The Controls page gains a `Slider` section after `Select`:
  - a horizontal slider, 0 to 100, at 40, with a linked label `Volume` and a
    caption `Volume: 40`, which the app sets on each change, rounded to a
    whole number;
  - one with a step of 25, 0 to 100, at 50, with a linked label `Step`;
  - a disabled one at 40, with a linked label `Disabled`;
  - a vertical one, 0 to 100, at 40, 120 units high, with a linked label
    `Vertical`.
  Now: slider-follow-ups R20: the section also has upright sliders with a step
  and disabled, and sliders with tick marks.
- **R28:** The Icons & images page gains a `Pointer area` section after
  `Image`:
  - a two-way view, 200 high and 320 wide or as wide as the page allows when
    that is less (toolkit-showcase R33), that keeps its center, holding a
    pointer area over a white picture of 320 × 200 pixels made of four image
    pieces of 160 × 100;
  - a border 1 unit wide in `field.border` that frames the view, just outside
    it, so it takes no place from the view or the pointer area: a press on
    the border reaches neither, and a place is still counted from the area's
    top left. Where the page is narrower than the bordered view, the view is
    2 units narrower than the page allows;
  - a select of `100%`, `200%`, `400%` and `800%`, at `100%`, that zooms it;
  - a caption `Pointer: none`, then `Pointer: <button> at <x>, <y>` for each
    event: the button as `left`, `right` or `middle`, and the picture pixel
    at the place, each number rounded down, negative ones too.

  A left drag draws a black line one picture pixel wide, joining each place
  to the one before; a left press draws one pixel. Places outside the
  picture draw nothing. Other buttons change only the caption.
- **R29:** `Slider` and `PointerArea` are their sections' keywords in
  `core/pages.cc`, `test_demo_coverage` passes with no exception added, and
  native tests cover R27's captions and R28's drawing and zoom.

### Tests and documents

- **R30:** A new reference case, `slider`, draws at scales 1 and 2, light
  and dark: horizontal and vertical sliders at the minimum, middle and
  maximum, and one each hovered, pressed, focused and disabled. A second,
  `scroll both`, draws a two-way view with both bars shown. The demo's page
  references are retaken where this task changes them, each checked by eye.
- **R35:** The smoke test gains two rows on the demo, each passing within 5
  seconds: `demo slider` drags the first slider's knob, and its new place and
  caption show; `demo pointer area` makes a left drag across the picture that
  ends outside its view, and the line shows.
- **R31:** The toolkit's `docs/reference.md` gains a `## Classes` row for
  each new class, `ScrollView`'s new calls and R24's limit. `docs/how-to.md`
  gains a section each for the slider, the pointer area, and showing and
  zooming a large image. `toolkit.map` exports the new symbols. The
  display's `docs/reference.md` describes the new messages and limits, what
  is kept for a busy app (R3, R10), and R19's roles in its Roles table. The
  demo's `docs/reference.md` names the slider in its `Controls` row and the
  pointer area in its `Icons & images` row. `docs/README.md` lists R34's
  record and the `canvas-slider` spec.
- **R32:** `docs/architecture/gui.md` changes before the code, as it asks:
  - The GUI first goal and the Not responding bullet say that sliders and
    pointer areas, as typing does, wait for a busy or hung app.
  - The Layers table's toolkit row names the slider and the pointer area.
  - "Service-side behaviours and bindings" says the toolkit, in the app,
    decides a slider's value and the worker draws it, and that the worker
    only forwards a pointer area's events.
  - The Protocol section gives the interface versions this task ends with.
  - The example of a binding, a label showing "a slider's value as a
    percentage", is replaced by one that doesn't have the worker follow a
    value the app holds.
- **R33:** Each earlier spec statement this changes gains a
  `Now: canvas-slider R<n>` line and a change log row: toolkit-demo's R24
  (R17), R26, R38, R40, R41, R72 to R75, Scene nodes' `scroll` row (R20),
  Accessibility roles, Theme additions (R19) and size limits (R24);
  toolkit-showcase's R12 and Demo window rows; spreadsheet's R13 (R22);
  file-tracking's R46 (R3, R10); scene-workers' R6 (R3, R10) and Scene nodes
  (R24) and R33 (R9); toolkit-polish-2's Shape fill definition and R12 (R19); toolkit-demo's
  Scene nodes' `grow` row, whose wire limit rises to 65,535 while `SetGrow`'s
  stays 1,000 (R15); scene-workers' `set-surface` row, whose pixels become
  optional (R26), and `pointer` row, and toolkit-demo's `scroll` message, which
  both gain modifiers (R6, R22); toolkit-demo's Thumb definition (R21) and its
  Control and Focusable definitions (R17), Scene nodes' `box` row (R5, R10, R17), Tree rules (R11,
  R19, R26) and the Limits row on input kept by a worker (R3, R10);
  steadier-speed-checks' Timed program definition (Q1, Q2); and toolkit-demo's
  Reference cases and Smoke test and desktop's Smoke test (R35).
- **R34:** A decision record, at the next free number (0046, as 0045 is taken),
  says how a large zoomed image is shown: image pieces the app composes in a
  two-way view, scaled by the renderer, with no canvas widget and the offset
  known only to the worker.

## Interfaces

New public calls. The design may add to them, not change what they do.

```cpp
// pointer_area.h
enum class PointerButton : std::uint8_t { kLeft, kRight, kMiddle };
enum class PointerPhase : std::uint8_t { kPress, kDrag, kRelease, kCancel };
struct PointerEvent {
  PointerPhase phase;
  PointerButton button;
  double x;  // Units from the area's left edge.
  double y;  // Units from the area's top edge.
  Modifiers modifiers;
  std::chrono::milliseconds time;
};
class PointerArea final : public Widget {
  PointerArea();
  template <std::derived_from<Widget> W>
  std::expected<std::reference_wrapper<W>, Error> SetContent(
      std::unique_ptr<W> content);
  void OnPointer(std::function<void(const PointerEvent &event)> handler);
};

// slider.h; Orientation is the toolkit's existing enum, which Separator uses.
class Slider final : public Widget {
  static std::expected<std::unique_ptr<Slider>, Error> Make(
      double minimum, double maximum, double value,
      Orientation orientation = Orientation::kHorizontal);
  std::expected<void, Error> SetRange(double minimum, double maximum);
  std::expected<void, Error> SetStep(std::optional<double> step);
  std::expected<void, Error> SetValue(double value);
  double Value() const;
  void OnChanged(std::function<void(double value)> handler);
};

// scroll_view.h
enum class ScrollAxes : std::uint8_t { kVertical, kBoth };
std::expected<void, Error> ScrollView::SetAxes(ScrollAxes axes);
std::expected<void, Error> ScrollView::SetKeepsCenter(bool keeps);
```

**App interface (`app.kdl`):** version 13, new messages from id 104, as
master is at version 12 with highest id 103.

**Worker interface (`worker.kdl`):** version 13, for R6's and R22's
modifiers: `pointer` and `scroll` gain a field, and there is no new message.
Version 12 and ids 54 and 55 are `steadier-speed-checks`', which was merged
into master first.

Both are checked again before the first change to a schema.

## Quality requirements

Q1 and Q2 are timed checks of the audit; no commit gate runs them. They are
judged by the shared rules of `docs/specs/steadier-speed-checks/spec.md`,
which owns the headroom, the number of runs, the wait for a quiet engine and
the one retry; this task sets only the targets.

- Each check does one warm-up, then five runs, each from a fresh start. The
  p95 below is one run's figure, and the fastest run's is the check's.
- The check prints its figure. It fails above the target times the shared
  headroom (1.10 there, so 18.37 ms), and says so when the figure is over the
  target but within the headroom.

The targets:

- **Q1:** With the app and the worker running together and the app idle, the
  time from a slider drag's arrival at the worker to the frame showing the
  knob at its new place has a p95 of at most 16.7 ms over 200 drags, one
  frame at 60 Hz.
- **Q2:** With R26's 256 image pieces in a two-way view of 1,280 × 800 units at
  scale 1, at 100% and at 800%, the worker draws each of 200 scrolled frames
  with a p95 of at most 16.7 ms. Each zoom has a figure of its own.
- **Q3:** An app built against master 12fe01f4's toolkit runs unchanged
  against the new one: no exported name is removed and no public class or
  struct changes layout, unless a decision record says why (ADR 0016).

## Constraints

- C++23, no exceptions or RTTI, `std::expected`, as the toolkit is today.
- ADR 0039: values and decisions live in the app. The grid (ADR 0043) is the
  example to follow. Nothing is modeled on `Switch`, `Checkbox`,
  `RadioGroup` or the split view's divider.
- ADR 0032: a new widget is composed from existing node kinds and generic
  properties where it can be. A new node kind is a decision to record.
- ADR 0035 and 0016: the widgets are the toolkit's public API.
- Prose uses American spelling; existing identifiers keep theirs. An idea
  for later goes in `.vibes/ideas/`.

## Assumptions

The user decided A1 to A5 on 2026-12-31:

- **A1:** The slider can be vertical as well as horizontal.
- **A2:** No tick marks.
  Now: slider-follow-ups R1: an app can turn tick marks on.
- **A3:** No cursor shape per pointer area: the arrow shows over one.
- **A4:** No trackpad pinch zoom.
- **A5:** A pointer area doesn't report moves with no button held.

The user also answered the open questions on 2026-12-31:

- **Decided (R14):** a press on the track moves the knob there. Not chosen:
  moving by the large amount toward the pointer.
- **Decided (R16):** the toolkit sets the key amounts. Not chosen: the app
  sets both.
- **Decided (R19):** the filled track and round knob. Not chosen: a plain
  track.
- **Decided (R10):** up to 1,024 drags are kept, so a line drawn while the
  app is busy keeps its shape. Not chosen: only the newest.
- **Decided (R22):** Shift+wheel scrolls grids across too. Not chosen:
  scroll views only.

The rest fill in details:

- **A6:** Values are `double`, so one slider serves both whole numbers and
  fractions. Not chosen: a template on the number's type.
- **A7:** Two-way scrolling is a setting, since a view today lays its
  content out as wide as itself, which wrapping text relies on.
- **A8:** `kCancel` (R9) is added to the brief's three events, so an app can
  end a stroke whose release never comes.
- **A9:** A slider doesn't scroll by the wheel, so a page scrolls on when
  the pointer crosses one.
- **A10:** The slider's value isn't given to assistive tools yet: that waits
  for the screen-reader API, as gui.md plans.
- **A11:** The display core already keeps a press's window grabbed until the
  release, for every button (`router.cc`), so R7 needs no new grab.
- **A12:** The worker forgets which modifiers are held when a window's focus
  changes (`Interaction::OnFocus`), so R6 and R22 need the display core,
  which tracks them for its shortcuts, to supply them.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | Interfaces | The worker interface does change, to version 13, with new fields and no new message | The design found in the code that the worker can't know the modifiers R6 and R22 need |
| 2026-12-31 | R33 | Names four further rows the design changes: `grow`, `set-surface`, `pointer` and `scroll` | R33 left them for the design to find |
| 2026-12-31 | R33 | Names five more toolkit-demo statements: the Control and Focusable definitions, the `box` row, Tree rules and the Limits row on kept input | design-1 project-docs-reviewer 1, spec-3 spec-reviewer 1 |
| 2026-12-31 | Q1, Q2 | Judged by the fastest of five runs after a warm-up, with the headroom, quiet wait and retry of `steadier-speed-checks`; the 16.7 ms targets stay | The user decided that speed tests must not flake |
| 2026-12-31 | R21 | An indicator stops short of the corner square, as a bar does | The spec gave the corner for bars alone; the thumb must not jump when the bar takes over |
| 2026-12-31 | R23 | Keeping the center also ends a held page, follows a view resized in the same commit, and counts a window resize that comes with a commit | The spec left these cases open |
| 2026-12-31 | R9 | A press also ends in `kCancel` when the display's core restarts | rebuild-1 bug-reviewer 2: the release never arrives, so the press stayed open and the window took no further one |
| 2026-12-31 | R5, R8, R11 | Says that a press begins only when no other button is held, and that a linked label takes its own presses | rebuild-1 spec-reviewer 2: the code, and tests of it, already do both |
| 2026-12-31 | R33 | Names toolkit-demo's Thumb definition | rebuild-1 project-docs-reviewer 3 |
| 2026-12-31 | R8 | Excepts a core restart or a new worker from the wait for every button to be up | rebuild-2 spec-reviewer 1: no release arrives for a button held through one |
| 2026-12-31 | R9 | A core restart also ends a press on a scroll bar, a divider, a button or text | rebuild-2 bug-reviewer 1: its release is lost too, so a thumb went on being dragged with no button down |
| 2026-12-31 | R12 | `SetStep` refuses the smallest double above 0 | rebuild-2 bug-reviewer 2: its half is 0, so the value became NaN |
| 2026-12-31 | R9 | A core restart also ends a press of a button by Space or Enter | rebuild-3 bug-reviewer 1: its release is lost too, so the button stayed pressed |
| 2026-12-31 | R33 | Names scene-workers' R33, and says R9 changes toolkit-demo's R74 and R75 too | rebuild-3 project-docs-reviewer 1 |
| 2026-12-31 | R28 | A gray `field.border` border, 1 unit wide, frames the demo's drawing area, outside the pointer area | The user asked for it: the white picture had no edge to show where to draw |
| 2026-12-31 | Interfaces | `steadier-speed-checks` was merged first, so its version 12 and ids 54 and 55 are in master | The note said what would follow from either order; rebuild-4 spec-reviewer 3 |
| 2026-12-31 | R33 | Names steadier-speed-checks' Timed program definition, and toolkit-demo's and desktop's smoke test statements | rebuild-4 project-docs-reviewer 1, 2 |
| 2027-01-01 | Out of scope, Definitions, R12, R14, R16, R19, R27, A2 | `Now: slider-follow-ups` lines: sliders can have tick marks, lock to them, and the demo shows them | slider-follow-ups R26 |
| 2027-01-01 | Out of scope, R3 | `Now: controls-state-in-app-part-1` lines: the flip controls' state and the divider's width are the app's, and their input is kept | controls-state-in-app-part-1 R23 |
