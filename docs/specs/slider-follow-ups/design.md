# Design: slider-follow-ups

Paths: `<D>` is `src/services/org.solibre.display`, `<K>` is
`src/libraries/org.solibre.toolkit`, and `<A>` is
`src/applications/org.solibre.demo`.

## Kind of software

A library (the libraries guide) for the toolkit, whose public API grows, and a
desktop app, the demo, which shows it. The display service gains theme roles
and one fix to its worker, and no other code.

## Approach

**The app works out the marks, and the worker lays out boxes.** Two new pure
core modules say what the mark values are and which marks show. The slider
turns the result into one more line of plain boxes beside the two it has. Its
marks are placed by `grow` shares, as the knob is, so they move with the track
in the same frame as a resize (R10), and the value's messages don't change.

**The app needs the slider's length only to leave marks out.** It hears it
through `report-size` and `box-sized`, asked for only while marks are on.

**A change of marks swaps the whole line.** The new one is built outside the
window and put in the old one's place in one step, which the toolkit tests
before anything changes. So a refusal leaves the old marks, with no code to
update boxes in place. The line is swapped only when what it shows differs, so
never for a drag.

Turned down:

- **Placing each mark at a position in units:** positions are whole units, so
  marks would be off the knob's center, and a resize would show them in the
  wrong place until the app answered.
- **A node kind or property for marks:** ADR 0032, and a new protocol version.
- **The worker leaving marks out:** it would know what a mark is (R18).
- **Listing every mark value:** a tiny interval has billions. The values are
  worked out from the form when asked for.
- **Guessing the length for the first frame:** a wrong guess shows marks that
  then change, and R10 allows a first frame without them.

No decision here is hard to reverse, surprising and a real choice at once, so
there is no new decision record. ADRs
[0032](../../adr/0032-new-widgets-compose-from-generic-node-properties.md) and
[0039](../../adr/0039-text-editing-lives-in-the-app.md) shape it.

## Components

### Mark values (`<K>/core/mark_values.*`, new)

- **Job:** R29's forms, and the values each describes on a range. Pure.
- **Depends on:** the standard library and the public `error.h`.
- **Interface:**
  - `MarkForm`, a variant of an interval, a percentage, a count and a list, and
    `CheckForm(form, minimum, maximum)`, which refuses by R2 and gives a list
    back sorted, with each value once.
  - `MarkValues(form, minimum, maximum)`: `Empty()`, `Lowest()`, `Highest()`,
    `Nearest(number)`, `Below(value)`, `Above(value)`, and for the layout the
    number of intervals, whether they are even, the share of the range of a
    multiple, and a list's values.
  - Each multiple is worked out from its index and what the app gave, never by
    adding up, and in halves, as `SliderModel` does, so a range wider than the
    largest double doesn't overflow. An interval too fine for doubles to tell
    apart allows every number, as such a step does.
  - `WholeMultiples(number, minimum, half_interval)`, how many whole multiples
    lie at or below a number, or none when they are too many to count, and
    `MultipleAt(count, minimum, maximum, half_interval)`, at most the maximum.
    They are the arithmetic of `SliderModel::Nearest` today, moved here
    unchanged, for a step and an interval alike. The millionth rule is
    `MarkValues`'s alone, so a step acts as today (R19). A percentage and a
    count work out a multiple from their own number in place of `MultipleAt`.
- **Entry points:** `mark_values.h`.

### Tick layout (`<K>/core/tick_layout.*`, new)

- **Job:** which marks show, and where each part of a slider with marks goes
  across it. Pure.
- **Depends on:** Mark values.
- **Interface:**
  - `TickLook`: R27's choices as numbers: both sides or one, whether the middle
    and the ends are longer, the closest distance, whether the bar is centered,
    a mark's length, gap and thickness, and its role's name.
  - `ShownMarks(values, track_length, distance)` gives each mark's share of the
    range and whether it is the middle or an end, in order, by R8 and R9. The
    track length is the spec's, and at 0 or below no mark shows. For an even
    interval it tries the numbers of intervals to show, from 100 down, and
    takes the first that R8 allows, so a huge number of intervals costs no
    more. Distances are compared with a millionth of a unit to spare, so
    rounding never drops a mark at exactly the closest distance.
  - `Across(look, knob_size)` gives R12's thickness, the knob's center when the bar isn't
    centered, and each mark's start and length. R12's table is a formula here,
    and a test holds the table.
- **Entry points:** `tick_layout.h`.

### Slider model (`<K>/core/slider_model.*`)

- **Job:** as today, every rule about a slider's value. It now also holds the
  form and the lock, as both decide the allowed values.
- **Depends on:** Mark values.
- **Interface:** gains `SetMarks(form or none)`, `SetLocked(bool)` and
  `Marks()`, the mark values or none while the marks are off.
  - `Nearest` asks the mark values while locked, and the step otherwise, whose
    multiples it gets from `WholeMultiples` and `MultipleAt`. Every
    other path already goes through it: `SetRange`, `SetStep`, `SetValue`,
    a press and a drag. `Key` uses `Below`, `Above`, `Lowest` and `Highest`
    while locked (R34).
  - `SetMarks` and `SetLocked` settle the value, and drop the remembered place
    of a press, only when the slider is locked before or after the call. So
    marks set in mid-drag on a free knob change nothing of the drag (R4). The
    grab always stays.
  - `SetRange` keeps the form, and a list keeps the values outside the range.
- **Entry points:** `slider_model.h`.

### Looks (`<K>/core/looks.*`)

- **Job here:** the records of the new boxes. **Depends on:** as today, and
  Tick layout, for `kPlainSliderThickness`.
- **Interface:** `SliderLineLook` takes an optional center for a bar that isn't
  centered; without one it gives today's record (R19). New: a look each for
  the marks' line, a cell of it and a mark.
- **Entry points:** `looks.h`.

### Tick line (`<K>/api/slider_ticks.*`, new)

- **Job:** the boxes of the marks. **Depends on:** Tick layout, Looks,
  `SliderPart`, which moves here from `slider.cc`.
- **Interface:** `TickLine(axis, look, knob_size, shown)`, built outside any
  window; it says whether it already shows a given look and marks.
- **Entry points:** `slider_ticks.h`, private to the toolkit.

```text
slider (box, report-size while marks are on)
├── track line, knob line      as today
└── marks' line                as long as the slider, R12's thickness across
    ├── cell                   grow: from the minimum's end to the first mark
    └── cell, for each mark    grow: from that mark to the next, or to the end
        └── mark               at the cell's start; two of them for both sides
```

- **Along:** the line is inset by half a knob less half a mark's thickness at
  its start, and half a knob plus half a thickness at its end. So each mark's
  center is exactly where the knob's is, before the worker rounds either to
  pixels, which is what R7's one pixel allows. The inset may be half a unit,
  which a padding can be today. Each cell's `grow` is the difference of two
  marks' places, each rounded to 65,535ths as the knob's is, so they add up to
  65,535 and no error builds up. A column runs from the maximum.
- **Across:** the line fills the slider's box and centers its cells there, or
  starts them at the edge when the bar isn't centered. Cells are as thick as
  R12's `auto` thickness, so in a thinner slider they reach out both ways
  around the track (R13), as the layout already lets a knob.
- **Size:** at most 305 boxes, for 101 marks on both sides.

### Slider (`<K>/include/solibre/toolkit/slider.h`, `<K>/api/slider.cc`)

- **Job:** the spec's Interfaces. **Depends on:** the components above.
- **Interface:** the spec's 14 calls and seven enums.
  - Each enum becomes `TickLook`'s numbers in `slider.cc`, and nowhere else.
    The core can't name them, as it includes no widget header.
  - **Layout (Q21):** the first member stays one pointer. It now points to a
    private `SliderState`: the model, the `TickLook`, the last length heard and
    the tick line. No member is added. The class's private functions keep their
    names and signatures, as the library exports those too; new ones join them.
  - **The knob's size** stays `SliderModel::kKnobLength`, its one home.
    `slider.cc` takes it from the length heard to get the track length, and
    passes it to `Across` and `TickLine`, as to `SliderLineLook` today.
  - Every setter goes through one function that takes the next model and look,
    and sends only the parts its call changes: the two lines' records when the
    bar moves, `report-size` when the marks go on or off, and the value's
    shares when the value changes. `SetRange`, `SetStep` and `SetValue` always
    send the shares, as today (R19).
  - Last, it swaps the tick line, if that shows other marks or another look
    than the next ones call for. `SetValue`, `SetStep` and
    `SetLocksToTickMarks` change neither, so they never reach the swap.
  - When a part is refused, those before it are put back, which takes no room,
    as their nodes are already due, and the call fails. Otherwise the slider
    keeps the new model and look. **One refusal doesn't fail the call:** a
    swap's, when the call leaves the marks and look called for as they were.
    That swap only tries again what `box-sized` was refused.
  - Turning the marks on with no length heard adds the line with no marks, so
    the thickness is right from the first frame (R10, R12).
  - `box-sized` keeps the length and sets the marks again. The length is kept
    after the marks are removed: the worker tells it again only when it is new
    to the worker.
  - `Point` measures a press from the knob's center across, which is 12 units
    from the edge when the bar isn't centered (R17).
- **Entry points:** `<solibre/toolkit/slider.h>`.

### Theme (`<D>/drawing/roles.h`, `<D>/themes/solibre.kdl`)

- **Job:** R14's six roles, last in the list. **Depends on:** nothing.
- **Interface:** the role names. A mark is inside the slider, a control, so it
  takes the `.disabled` role with no new code, and as no `.hover` or
  `.pressed` role exists, neither state changes it.
- **Entry points:** `roles.h`.

### Demo (`<A>/pages/slider_section.*`, new)

- **Job:** R20 and R21. **Depends on:** the public toolkit.
- **Interface:** `AddSliders(section)`, as `pointer_section.h` has its own. The
  section moves out of `controls_page.cc`, first and with no other change.
  - A horizontal slider keeps its label to its left.
  - A vertical slider, `Vertical` included, gets its label above it, in a
    column. Side by side they then take two lines at 360 units: the three
    without marks, then the two with them. With labels beside them they'd take
    three. A test checks the fit with the real font.
- **Entry points:** `slider_section.h`.

### Stack sidebar (`<K>/api/stack_sidebar.cc`)

- **Job:** R35. **Depends on:** its strip, as before.
- **Interface:** none changes. A change of the strip's rows marks it stale, and
  it is rebuilt only while the pane is compact: then at once, else when the
  mode turns it compact. A strip left behind by a compact pane stays as it was,
  hidden.

### Display worker (`<D>/display-worker/core/window_scene.cc`)

- **Job:** R10's first frames. A window's scene notes the boxes that ask for
  their size when it is shown, as on each later commit, so its first layout
  sends their `box-sized`.
- **Interface:** none changes: no message, field or protocol version.

## Boundary types

| Boundary | Types | Converted in |
| --- | --- | --- |
| App to toolkit | `double`, `int`, lists of `double`, the enums | `slider.cc` to `MarkForm` and `TickLook` |
| Model to layout | `MarkValues` | never: shares of the range come out |
| Toolkit to worker | `set-box`: `grow`, `padding`, sizes, a role's name, `report-size` | `slider_ticks.cc`, `looks.cc` |
| Worker to toolkit | `box-sized` in whole units; `box-pointer` and `key` as today | `slider.cc` |

## Flows

1. **Setting marks or a choice (R1 to R4, R27 to R30):** the call → a copy of
   the model or look → `CheckForm` → the next `ShownMarks` → the swap → kept.
   `OnChanged` doesn't run.
2. **First show (R10):** window shown → first frame, with no marks → `box-sized`
   → `ShownMarks` → the swap → next frame.
3. **Resize (R10):** the worker lays the line out at the new length, with the
   marks it has → `box-sized` → a swap only if other marks now show.
4. **Drag or key (R16, R34, Q22):** canvas-slider's flows 1 and 2. Only
   `Nearest` and `Key` differ while locked. Four `grow` shares are sent, as
   today, and the tick line isn't touched.
5. **Removing marks (R1, R19):** the line leaves, `report-size` goes off and the
   lines' records become today's. The look and the lock stay.
6. **A new worker:** the window's replay sends every box, and the new worker
   reports the length again, which changes nothing.

## State and concurrency

One thread, the app's event loop, as today.

| State | Owner |
| --- | --- |
| The form, the lock, range, step and value | `SliderModel` |
| R27's choices, the length last heard | `SliderState` |
| Which marks show | the tick line, worked out again from the two above |
| The boxes' places | the worker's layout |

Marks are worked out before any handler runs, and setting them runs none, so a
handler that destroys the slider in a drag is as safe as today.

## Errors

- R2's refusals come from `CheckForm`, before any box is built. The rest are
  the toolkit's own, such as too many nodes, too deep or too many changes.
- A swap that `box-sized` asks for and the window refuses, such as for too many
  nodes, has no caller to tell. The marks shown stay, and the next length, or
  the next call that sets the range, a form or a choice, tries again. So a
  slider in a nearly full window may show other marks than its length calls
  for, and its value can still be set.

## Dependencies

None new. The guides are those of the brief.

## Shared files

Two branches are open beside this one. Conflicts are likely in:

| File | `vibe/basic-widgets` | `vibe/controls-state-in-app-part-1` | This task |
| --- | --- | --- | --- |
| `<K>/core/looks.*` | the progress bar's looks | the divider's look | the slider's looks |
| `<A>/pages/controls_page.cc` | the progress section moves out | none expected | the slider section moves out |
| `<A>/tests/render/test_demo_boxes.cc`, `test_demo_window.cc` | new sections | perhaps its controls' tests | the slider section |
| `tests/smoke/references/demo-boxes.txt` and demo pictures | retaken | none (R18 there) | retaken |
| `GLOSSARY.md`, `docs/README.md`, `<K>/docs/reference.md`, `how-to.md`, `<A>/docs/reference.md`, the earlier specs | added lines | added lines | added lines |

This task leaves alone the `Makefile`, `edits.*`, `widget_node.*`, `node_state.*`,
`window_model.*`, `dispatch.*`, the protocol and the worker, which
`controls-state-in-app-part-1` changes, but for one line of the worker's
`window_scene.cc`. Whichever branch merges second takes
`demo-boxes.txt` and the pictures again after its rebase, never by hand.

## Testing

- **Mark values, tick layout, slider model:** unit tests with R6's, R8's,
  R29's, R30's and R32's to R34's acceptance cases, and the edges: an interval
  of the smallest usable double, a range as wide as doubles go, 101 and 102
  list values, and a distance met exactly. R12's table is written out in the
  test. The step's existing tests pass unchanged.
- **`test_slider_ticks.cc`, new, in `<K>/tests/api/`:** the boxes sent, R1's
  and R28's defaults, all 864 combinations (R23), each refusal leaving the boxes
  and the value alone, a window with no room left for the line, a `box-sized`
  that changes the marks and one that doesn't. After a `box-sized` swap is
  refused, `SetValue`, `SetStep`, the lock and a choice set to what it already
  is all succeed, a form that calls for other marks that don't fit is refused,
  and the marks appear at the next such call once there is room. For R19, the
  messages of a slider without marks are those `test_slider.cc` already holds,
  with no `set-box` for the slider's own box or its two lines.
- **R7, with the worker's own layout:** the device pixels of the knob and each
  mark, at scales 1, 1.25, 1.5 and 2, several lengths, both directions and both
  thicknesses.
- **R10, R16 to R18, R31, R34, with the real worker:** beside
  `test_pointer_loop.cc`. They hold the app's turn back to show that nothing
  moves until it answers, and resize a window to show the marks move with the
  track in one frame. A window that commits nothing after it opens shows its
  marks, and `test_window_scene.cc` checks that a box which asks in the first
  commit is told its size once.
- **`slider ticks` case (R23):** `slider_ticks_case.h`, run by the program that
  runs `slider_case.h`. Its run lets the worker lay out and report the lengths
  before the picture is taken, which `slider_case.h` doesn't do, as without
  them no marks show. The `slider` pictures stay as they are.
- **Theme:** the role lists of `test_roles.cc` and `test_theme.cc`, and R24's
  three pairs in `test_theme_contrast.cc`.
- **Demo:** `test_demo_window.cc` checks the section's sliders, moves `Tick
  marks, locked` by a press and a key, and checks that the first turn leaves
  room under the limit of changes. `test_demo_worker.cc`, which has the real
  font and layout, checks at 360 units wide that no label or slider is cut off
  and that the vertical ones take two lines.
- **Smoke (R22):** no script changes. `demo-boxes.txt` is made again by its
  test. The longer section moves the page's progress bar further down, so
  `controls-slider-progress` may lie below the window; the picture check
  already takes a box that reaches past the screen.
- **Q21:** checked once, as canvas-slider's Q3 was: the demo built at 0cda2d73
  runs with the new library, and `nm -DC` of the two shows no name lost.
- **Q22:** the audit's `slider speed`, unchanged. No speed test is added.

The new core and `api/` tests are named after their sources, so the `Makefile`
finds them and doesn't change.

## Traceability

| Id | Components |
| --- | --- |
| R1, R28 | Slider; Slider model |
| R2, R3, R29, R32 | Mark values; Slider |
| R4, R30 | Slider model; Slider |
| R5, R31, R33, R34 | Slider model; Mark values |
| R6 | Mark values; Tick layout |
| R7 | Tick line |
| R8, R9 | Tick layout |
| R10 | Tick line; Slider (flows 2, 3); Display worker |
| R11, R12, R13 | Tick layout; Looks; Tick line |
| R14 | Theme; Tick line |
| R15 | Tick layout |
| R16, R17 | Slider |
| R18 | Slider model; Slider; Boundary rules |
| R19 | Looks; Slider (flow 5) |
| R20, R21 | Demo |
| R22 | Demo; Testing |
| R23 | Testing |
| R24 | Theme; Testing |
| R25, R26 | the documents they name |
| R27 | Tick layout; Slider |
| R35 | Stack sidebar |
| Q21 | Slider; Testing |
| Q22 | Slider (flow 4); Testing |

## Boundary rules

No gate rule or breach is added or changed. Existing rules of `check-lines.sh`
hold these:

- **The worker, the protocol and the scene rules never name a slider**
  (`worker-no-slider`), **and no node kind is added** (`node-kinds`).
- **Only the slider and its model include `slider_model.h`**
  (`slider-value-home`). So `slider_ticks.*` takes marks, never the model.
- **`core/` includes no widget header and nothing of `api/`**
  (`toolkit-escape`), which is why the enums stop at `slider.cc`.
- **A public header includes only public ones** (`toolkit-public-include`), and
  the demo's pages only the public toolkit (`app-include`).

Two more are conventions, seen in review and in tests that need no window, as
a rule for them would be a gate change for little gain:

- `mark_values.*` and `tick_layout.*` include nothing of the node model.
- Outside each component, code and its tests use only its entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2027-01-01 | Stack sidebar (new, R35) | The strip is made only while the pane is compact | Making it in the demo's first turn took the turn past the limit of 4,096 changes |
| 2027-01-01 | Demo (Testing) | The check at 360 units wide is in `test_demo_worker.cc` | `test_demo_window.cc` runs over a fake platform, which lays nothing out |
| 2027-01-01 | Display worker (new) | A window's scene notes the boxes that ask for their size when it is shown, not only on a later commit | A window that committed nothing more showed a slider with no marks (R10). Approved by the user |
| 2027-01-01 | Looks | It depends on Tick layout too | A slider's line is as thick as `kPlainSliderThickness`, which `tick_layout.h` holds |
