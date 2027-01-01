# Spec: basic-widgets

## Summary

The toolkit `org.solibre.toolkit` gains six things an app expects of a
widget set: a value and an optional percentage label on `ProgressBar`, and
the new `GroupBox`, `CollapsibleSection`, `NumberField`, `InputDialog` and
`ProgressDialog`. The app holds every value and decides each change (ADR
0039); the scene worker draws what it is sent and forwards input. All six are
built from what the display already offers, with no protocol or display
change. The demo app shows each one, determinate progress bars such as 50%
among them. App authors are the users; `color-widgets` and Image Editor will
use the number field.

## Scope

**In scope:**

- The six parts in the toolkit, with its docs, export list and tests.
- Their sections in the demo, with its docs, tests and reference images.
- `GLOSSARY.md`, `docs/README.md`, gui.md's toolkit row, and `Now:` lines in
  the earlier specs this changes (R46).

**Out of scope:**

- Any change to `app.kdl`, `worker.kdl`, the display worker or the display
  core; and to the commit gate, the audit, the breaches or Docker.
- The other session's work: `FormRow`, `SegmentedControl`, tool buttons,
  `Slider`, `PointerArea` and the color widgets.
- A spinner, and up and down buttons that repeat while held.
- A checkable group box; a mode that keeps one section open at a time;
  animating a section's height or a progress bar's width; an input dialog for
  numbers, choices or passwords; any app but the demo using the new parts.
- Giving assistive tools a progress value: the scene has no place for one,
  and the screen-reader API comes later (gui.md).

## Definitions

Glossary terms are as `GLOSSARY.md` says, with this task's: Progress bar,
Group box, Collapsible section, Number field, Input dialog and Progress dialog.
toolkit-demo, toolkit-parts, toolkit-polish and toolkit-showcase are
the specs in `docs/specs/<name>/spec.md`.

- **Refused:** the call gives `Error::kOutOfRange`, changes nothing and calls
  no handler.
- **Title:** 1 to 255 bytes of display text, unless a requirement says
  otherwise; any other is refused.
- **Determinate:** of a progress bar, having a value; without one it is
  **indeterminate**.
- **Typed text:** what a number field's text holds since the user last edited it
  and before it is committed.
- **Commit:** a number field taking its typed text as its value (R21).
- **Places:** the number of decimal places a number field or a percentage shows.
- **Ways out:** of a dialog, Escape, its close button and Super+W.
- **Closeable:** of a progress dialog, one the user can close (R38).

## Requirements

### Every part

- **R1:** The worker holds no value of a new widget: not the progress value,
  whether a section is expanded, nor a number field's number. For
  `CollapsibleSection` and for `NumberField`, a test shows that the press or key
  reaches the app, and that the worker draws the new value only once the app
  sends it.
- **R2:** Each part is made of existing node kinds and properties; no node
  kind, property, message or theme role is added.
- **R3:** After a worker is replaced, each part is shown as it was: the same
  value, expansion, text and enabled state.
- **R4:** A disabled part, disabled itself or through an ancestor, draws and
  behaves as toolkit-polish R1 to R10 say. A disabled progress bar's track
  and bar draw unchanged, and its percentage label dims as a `Label` does.
  The focus ring setting (toolkit-polish R55) covers a section's header, not
  its content, and a number field's text field.

### ProgressBar

- **R5:** `ProgressBar` has an optional value from 0 to 1, none when made, so
  every existing use stays indeterminate and looks as it does today. The app
  sets, clears and reads it. A value below 0, above 1 or NaN is refused.
- **R6:** A determinate bar fills its track from the leading edge by its
  value, to the nearest thousandth: at 0 only the track shows, at 1 the bar
  covers it, and a small value gets no least width. It doesn't move, and a new
  value shows at once. Acceptance: in a 200-unit track, 0.5 draws a
  100-unit bar at the track's leading edge.
- **R7:** Setting a value ends the running animation, and clearing it starts
  the animation again. A window whose only motion was that bar then draws no
  frame until something changes (toolkit-demo R46).
- **R8:** The app turns a percentage label on and off, off when made, and sets
  its places, 0 to 3, 0 when made; any other is refused. The places are kept
  while the label is off. With it off the bar looks as it does without one.
- **R9:** The label shows the value times 100 with exactly its places, `.`
  before them, then `%`, rounded to the nearest, halves up; but a value below
  1 never shows 100: it shows the greatest percentage below 100 its places
  allow. Acceptance: 0.5 shows `50%`; 0.29 `29%`; 0.996 `99%` with 0 places
  and `99.6%` with 1; 0.9999 `99.9%` with 1; 1 `100.0%` with 1.
- **R10:** The label sits after the bar's trailing end and takes the same width
  for every value at its places, so the bar's track keeps its length as the
  value changes. While the bar is indeterminate the label shows nothing and
  keeps its room.

### GroupBox

- **R11:** `GroupBox` shows a title above a rounded, bordered box holding one
  content widget, looking as [Looks](#looks) says. The app sets and reads
  the title and sets the content; new content replaces the old, and with none
  the box is empty. The box takes the group box's width, and the content
  stretches to the width inside the box's padding.
  - Acceptance: the box is as wide as the group box, and the content is 24
    narrower than the box.
- **R12:** The title may be none; no title line and no gap for it are then
  drawn. An empty text is refused, as Title says.
- **R13:** The group's accessible name is its title, none without one, on a
  node of the role `group`, unless the app gives one with `SetLabel`.
- **R14:** Disabling the group box dims its title and disables its content;
  its border stays as it is.

### CollapsibleSection

- **R15:** `CollapsibleSection` shows a header, a chevron and a title, over
  one content widget. Expanded, which it is when made, the chevron points down
  and the content shows below; collapsed, it points right and the section is
  as high as its header. The header and the content stretch to the section's
  width.
  - Acceptance: in a section 200 wide, the header and the content are each
    200 wide.
- **R16:** The content of a collapsed section is hidden, not removed: it draws
  nothing and takes no room, press or focus, and keeps its state, such as a
  field's text and caret. A control in it that had focus loses it, as in a
  tab that stops being selected (toolkit-parts R70), and a text field's undo
  steps then go, as on any loss of focus.
- **R17:** A click anywhere on the header, or Space or Enter while it has
  focus, expands or collapses the section and calls the app's handler with
  the new state. The header is one Tab stop. The app's own call changes the
  state without calling the handler.
- **R18:** The header's accessible name is `Collapse <title>` while expanded
  and `Expand <title>` while collapsed. A section's title is at most 128
  bytes, so the name is never cut.
- **R19:** New content replaces the old and is hidden at once in a collapsed
  section. A section with no content still toggles.

### Number field

- **R20:** `NumberField` shows a number in a text field with an up and a down
  button at its end. The app sets, in one call, its least and greatest value,
  its step and its places, 0 to 100, 1 and 0 when made; and it sets and reads
  the value, 0 when made. [Limits](#limits) gives what is refused. A new range
  rounds the value to the new places, then moves it to the nearest limit when
  outside, and replaces any typed text, calling no handler. Acceptance: 0.55
  at 2 places becomes 1 when the range is set to 0 to 10 with 0 places.
- **R21:** Enter in the field, keypad Enter included, and the field losing
  focus commit its typed text, also when it loses focus because the app
  disabled or hid it. Text that is a number ([Numbers](#numbers)) is rounded to the places,
  then moved to the nearest limit when out of range, and becomes the value;
  any other text, an empty one included, leaves the value as it was. The
  field then shows the value. The window losing keyboard focus commits
  nothing, since the field keeps its focus then (source:
  research/field-keys.md).
- **R22:** A click on a button first commits any typed text, then moves the
  value one step up or down, stopping at the limit: 8 with step 5 and
  greatest value 10 becomes 10. The click leaves the focus where it was, so
  no focus loss commits the text for it (source: research/field-keys.md). A
  click calls the handler of R25 at most once, with the final value.
- **R23:** Up and Down in the focused field, with no modifier, commit and step
  as R22 says, once for the press and once for each repeat while held. They
  commit even when the button is disabled; a committed value at the limit
  then steps no further. The window's `OnKey` hears neither. With a modifier they do what they do in any `TextField` (source:
  research/field-keys.md).
- **R24:** The up button is disabled while the value, read as R26 says, is the
  greatest, the down button while it is the least, so typed text counts as it
  is typed. A click on a disabled button does nothing. Neither button is a Tab
  stop. Acceptance: at 100 of 0 to 100, type `50`: the up button is enabled,
  and a click on it, or Up, gives 51 and calls the handler once.
- **R25:** The app's handler gets the new value once after a commit, a click or
  a key that leaves the value different from the last one committed before it,
  a commit the click or key makes first being part of it, and isn't called
  otherwise, nor for the app setting the value or the range. A value the app's
  call leaves counts as committed; typed text doesn't. Acceptance: at 10, type
  `25` and press Enter: the handler gets 25. At 100 of 0 to 100, type `99` and
  press Up: the value is 100 again and the handler isn't called.
- **R26:** Reading the value while there is typed text gives what a commit
  would make it, committing nothing, since a click on a dialog's button takes
  no focus from the field and so commits nothing. Acceptance: with value 10,
  type `25` and click another button of the window: its handler reads 25.
- **R27:** The app setting the value replaces any typed text. A value is
  rounded to the places first.
- **R28:** A number field's edits and steps stay out of its window's undo stack;
  Super+Z in the field undoes only text typed since its last commit, step or
  value or range set by the app. Acceptance: at 10, type `25`, press Enter,
  then Super+Z: the field still shows `25`, and leaving it calls no handler.
- **R29:** A label linked to a number field, and `SetLabel`, name its field, and a
  click on the label focuses the field. The buttons' accessible names are
  `Increase` and `Decrease`. The field may take its window's first focus, as
  any `TextField` does, unless the app says not.

### InputDialog

- **R30:** `InputDialog` asks for one line of text in a dialog of a text, a
  field and two buttons, cancel and default, `Cancel` and `OK` unless the app
  words them (1 to 64 bytes each). Its owner, stacking, title and errors are
  `PromptDialog`'s, and it never blocks its owner (ADR 0024).
- **R31:** The app may give a starting text, a placeholder and a maximum
  length, within `TextField`'s limits; one outside them, or a starting text
  longer than the maximum, is refused and nothing is shown. The field has
  focus, with the caret after its text, once the dialog has keyboard focus.
- **R32:** The app may give a check, a function of the field's text that says
  whether it is acceptable. It runs for the starting text and after each
  edit. While it says no, the default button is disabled and Enter answers
  nothing, wherever the focus is but on the cancel button. Nor does a click
  on the default button the display sent before it was disabled, or one on a
  button the turn had no room to draw disabled. With no check every text is
  acceptable, an empty one included.
- **R33:** The default button, or Enter, answers with the field's text. The
  field passes its own Enter, keypad Enter included, to the dialog, since a
  field's Enter never reaches the window's `OnKey` (source:
  research/field-keys.md). The cancel button, the ways out and the owner closing answer none.
  The dialog closes, then the handler is called once, in a later turn, however
  many presses or keys came. `Close` closes it calling no handler.
- **R34:** The field's accessible name is the dialog's text.

### ProgressDialog

- **R35:** `ProgressDialog` shows a text, a progress bar and, when the app
  gives its title (1 to 64 bytes), a cancel button. When showing it the app
  may also give a starting value, none unless given; the places of a
  percentage label, which is off unless they are given; and whether the dialog
  is closeable, which it isn't unless the app says so. R5 and R8 say what is
  refused, and then nothing is shown. Its owner, stacking, title and errors
  are `PromptDialog`'s, and it never blocks its owner. It shows at once, its
  first frame showing the starting value; an app that wants quick work to
  show none waits before showing it.
- **R36:** While it is open, the app changes the text and the value, by R5's
  rules, and the dialog keeps its size. A text that showing the dialog would
  refuse is refused, and the old one stays. Reaching 1 doesn't close it.
- **R37:** The cancel button, and Escape when there is one, ask the app to
  cancel: the button is disabled, the dialog stays open, and the cancel
  handler is called once, in a later turn. Later presses of either do
  nothing. The dialog then closes by the app's `Close`, or as R38 and R39 say.
- **R38:** The close button and Super+W close a closeable dialog, before or
  after a cancel, and so does Escape when it has no cancel button. A dialog
  that isn't closeable has no close button, and Super+W does nothing to it,
  nor Escape when it has no cancel button.
- **R39:** When the user closes the dialog, or its owner closes, closeable or
  not, the closed handler is called once, in a later turn. The cancel handler
  isn't: closing stops no work, and the app may show a new dialog with the
  work's value then. The app's `Close` calls neither. After any of these the
  app reaches the dialog only through its `DialogHandle`, whose `IsOpen` is
  false.
- **R40:** `PromptDialog` and `MessageDialog` keep their look, size and
  behavior.

### Demo

- **R41:** The demo shows the sections of [Demo sections](#demo-sections),
  each with its child row in the sidebar and its class names as keywords, by
  toolkit-showcase's layout rules (R29, R30, R33). The coverage test
  (toolkit-showcase R34) finds every new class.
- **R42:** The smoke test passes with its scripts unchanged. They leave out
  as moving only the boxes `controls-progress` and `controls-slider-progress`,
  which are the indeterminate bar's box in `demo-boxes.txt` with its section's
  heading at the top and with Slider's, so those names stay that bar's, and
  that bar stays the only part of the Controls page that moves by itself. A
  demo test checks this.
- **R43:** Reference images hold no moving part at a time that differs between
  runs. Each reference image retaken, native or smoke, names its cause in the
  change log; every other stays unchanged.

### Docs and tests

- **R44:** The toolkit's `reference.md` gives each new class a row and
  `ProgressBar`'s row its value and label, and `how-to.md` a section for each
  part. The progress bar's says to give one with a label no height below the
  label's line. The number field's says how to take an undo step from its handler
  and that R26 makes reading it in an `OK` handler safe. The progress
  dialog's says when to make one closeable, how to show one again for work
  that went on, to check `IsOpen` when work ends, and how to wait before
  showing one. The demo's `reference.md` and the documents in Scope follow.
- **R45:** Native tests name `Covers: basic-widgets Rn` for R1 to R43, with
  each refusal, each limit of the number field, each way a dialog ends, and render
  tests of each look in the light and dark variants. Among them are the cases
  no test covers today (source: research/field-keys.md): a focus key taker
  hearing Up and Down from a focused `TextField`, and not Super+Up; keypad
  Enter in a plain field; and, in a dialog's focused field, Enter and keypad
  Enter answering once and Escape canceling.
- **R46:** These gain `Now: basic-widgets` lines and change log rows:
  toolkit-demo's `ProgressBar` row of Toolkit API and its R26 (a number
  field takes Up and Down); toolkit-showcase's Demo window; toolkit-polish
  R10 (the percentage label dims); toolkit-parts R38 and spreadsheet's
  `Dialog` row of Toolkit API, which except the progress dialog (R37, R38);
  and each other the design finds.

## Interfaces

### Toolkit API

The design gives the exact names; toolkit-parts R37 (optionals) holds.

| Class | Calls |
| --- | --- |
| `ProgressBar` | set the value (`std::optional<double>`), read it; turn the percentage label on or off; set its places |
| `GroupBox` | made with a title or none; set and read the title (`std::optional<std::string>`); `SetContent` |
| `CollapsibleSection` | made with the application and a title; set and read the title; `SetContent`, `SetExpanded`, `IsExpanded`, a handler given the new state |
| `NumberField` | set the range (least, greatest, step, places); set and read the value; `Focus`; `SetFirstFocus`, true unless set; a handler given the value |
| `InputDialog` | `Show(application, owner, title, text, options)`, the options being R30 to R32's; `OnAnswer(optional<string>)` |
| `ProgressDialog` | `Show(application, owner, title, text, options)`, the options being R35's: cancel title, starting value, percentage places, closeable; set the text; set the value; a cancel handler; a closed handler |

### Looks

| Part | Look |
| --- | --- |
| Progress bar with its label | a bar 6 high, gap 8, then the percentage in `font.body`, `text.body`, aligned to its trailing end; both centered on the label's line, which is the part's height unless the app sets one |
| Group box | title in `font.body`, `text.body`, one line ending in an ellipsis; 8 below it a box with a 1-unit `card.border`, radius `card.radius`, padding 12 and no fill, which takes the height left |
| Collapsible section | header as wide as the section, 28 high, looking as a sidebar list's row does, hover and pressed included: a 16-unit stock chevron, gap 8, the title in `font.body` ending in an ellipsis; content 8 below it, not indented |
| Number field | 120 wide unless set, 36 high: a text field that takes the room left, gap 4, then the up button over the down button, each 24 × 18, showing `▲` and `▼` |
| Input dialog | `PromptDialog`'s, 420 × 208, the field as wide as the text, between the text and the buttons |
| Progress dialog | `PromptDialog`'s, 420 × 178, a bar 6 high between the text and the button; without a button 420 × 130; with the percentage label, whose line is 20 high there, 14 higher in both cases |

### Numbers

A number field shows its value with exactly its places, `.` before them, `-` for a
negative value, no grouping, and never `-0`. As typed text it takes an
optional `+` or `-`, then ASCII digits with at most one `.` among or beside
them and at least one digit, spaces around the whole ignored: ` 7`, `.5` and
`-3.` are numbers; `1e3`, `1,000` and `5 px` are not. Rounding is to the
nearest, halves away from zero.

### Limits

| What | Refused when |
| --- | --- |
| Number field's least and greatest value | not finite, beyond ±1,000,000,000, or least above greatest |
| Number field's step | not finite, above 1,000,000,000, or not above 0 once rounded to the places |
| Number field's places | outside 0 to 6 |
| Number field's value set by the app | not finite, or outside the range once rounded |
| Number field's typed text | the field takes at most 32 characters |

Least and greatest are rounded to the places as the value is.

### Demo sections

New sections by page; the page's other sections keep their order.

| Page and place | Section: what it shows |
| --- | --- |
| Controls, today's place | Progress bar: the indeterminate one; then three without the percentage label, at 0%, 50% and 100%, each named so by a `Label` before it; then two at one third with it, showing `33%` and `33.33%`; then one with it at 50% that the buttons `Less` and `More` move by 10%, stopping at 0% and 100% |
| Controls, after Progress bar | Number field: whole numbers 0 to 100 at 10, caption `Value: 10`; `Decimals`, 0 to 1, step 0.05, 2 places, at 0.50; `At its limit`, 0 to 10 at 10; and a disabled one |
| Layout, last | Group box: `Shipping`, holding a checkbox `Gift wrap` and a text field; and a disabled one, `Billing`, holding the same |
| Layout, last | Collapsible section: `Details`, expanded, holding a text field; and `More options`, collapsed, holding a checkbox; caption `Details: expanded` |
| Windows & dialogs, last | Input dialog: `Show Input Dialog`, asking `What is your name?`, caption `Name: <text>` or `none`; and `Show Checked Input Dialog`, whose check takes only ASCII digits, at least one, caption `Number: <text>` or `none` |
| Windows & dialogs, last | Progress dialog: `Show Closeable Progress Dialog` and `Show Locked Progress Dialog`, as below |

Each `Show` button raises its dialog when it is open. The two progress
dialogs run pretend work on a timer, each with a caption showing how far it
has come, dialog open or not: `Copying: none`, then such as `Copying: 40%`,
then `finished` or `canceled`, and the same with `Updating`. Each closes at
100%.

- **Closeable:** titled `Copying`, closeable, with `Cancel` and a percentage of
  0 places; its work takes 10 seconds. Closing it leaves the work going, and
  the button then shows it again at the work's value. `Cancel` stops the work
  and changes the text to `Canceled`; the dialog stays, its button disabled,
  until the user closes it. After a cancel or a finish, the button starts the
  work afresh from 0% with `Cancel` enabled.
- **Locked:** titled `Updating`, not closeable, with no cancel button and a
  percentage of 1 place; its work takes 5 seconds.

Closing the demo's window ends both works, and neither timer does anything
more.

## Quality requirements

- **Q1:** An app built against d5d433e9's toolkit headers runs against the
  new library unchanged: no exported name is removed or changes meaning, and
  no existing public class changes layout (ADR 0016).
- **Q2:** The commit gate and the audit pass with no rule, floor or limit
  changed.
- **Q3:** In QEMU after `make run`, R5 to R43 work under the host's mouse and
  keyboard.

## Constraints

- C++23 on musl, no exceptions or RTTI, errors as `std::expected`; the
  existing theme roles and stock icons only.
- ADRs 0003, 0021, 0023, 0024, 0032, 0037 and 0039 hold.
- `Switch`, `Checkbox`, `RadioGroup` and the split view's divider changed in
  the worker when this was designed, and hold their state in the app since
  `controls-state-in-app-part-1`.
- `canvas-slider` changes some of the same toolkit and demo files, so each new
  demo section has a file of its own. The rules of its `slider_model` aren't
  the number field's: it snaps values to whole steps from the minimum and
  knows no decimal places or typed text. The number field has rules of its own
  and copies none of `slider_model`'s.
- Demo reference images are taken last, after a rebase on master.
- American spelling.

## Assumptions

- **A progress dialog isn't closeable unless the app says so.** A closed one
  leaves work going out of sight, with nothing to cancel it by, unless the
  app gives the user a way to show it again; so the app opts in once it has
  one.
- **Escape never closes a dialog that has a cancel button,** even once it is
  canceled, so a second press or a held key doesn't also close it.
- **A progress dialog's percentage and closeability are fixed when it is
  shown,** so it never changes size or title bar while open.
- **A percentage has at most 3 places,** which is finer than a bar shows.
- **Enter in the first moments of an app may come before its typed text:**
  typing waits until the theme's fonts are ready and Enter doesn't, for every
  `TextField` (source: research/field-keys.md, read from the code, not seen).
  This task leaves that as it is.
- **A click on a section's header leaves the focus where it is,** as every
  button's click does (toolkit-demo R22), unless the focus was in the content
  it hides.
- **A number field stops at its limit** and doesn't wrap, and a step from a typed
  value that is no multiple of the step isn't snapped to one, as in Qt.
- **One call sets a number field's whole range,** so no order of calls can leave it
  invalid on the way.
- **The dialogs' heights** add the field or bar and one gap to today's 160, so
  the text keeps the room a prompt dialog gives it.
- **An input dialog's starting text isn't selected:** `TextField` has no call
  to select, and adding one is no part of this.
- **An app wanting undo of a number field's changes** registers the step from its
  handler, where it knows what the number changed.
- **Demo sections go last on their pages** where they can, so fewer reference
  images change; the number field goes before Tooltip, which moves anyway as the
  Progress bar section grows.
- **`canvas-slider` changes none of the key and focus behavior** the number
  field and the input dialog rest on, as read at e96289e4 (source:
  research/field-keys.md).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | R25 | The handler is called once when a commit, click or key leaves the value different, and not when a commit and a step cancel out; acceptance added | Round spec-2, spec-reviewer 1: "a commit or step that changed it" left that case open |
| 2026-12-31 | Constraints | The stepper has its own rules, instead of using `slider_model`'s once `canvas-slider` is in master | Reading `slider_model` for the design showed nothing the two share beyond a clamp to a range |
| 2026-12-31 | R12, R13, Toolkit API | A group box's title may be none, an optional, instead of empty; an empty text is refused | Round design-1, project-docs-reviewer 1: ADR 0023 allows no empty text as "no title" |
| 2026-12-31 | R25 | The value is compared with the last one committed, which the app's own calls count as; acceptance for a plain commit added | Round spec-3, spec-reviewer 1: R26 let "before" be read as the typed value |
| 2026-12-31 | Assumptions | The sentence leaving `slider_model` and the demo files to the design is gone | Round spec-3, spec-reviewer 2: the design has checked both |
| 2027-01-01 | R11, R15 | Content stretches to the width of a group box and of a collapsible section; acceptance added | Building batch 3 showed the spec said nothing of the width, and content that does not stretch leaves a field with none |
| 2026-12-31 | R29, Toolkit API | `Stepper` gains `SetFirstFocus`, true unless set | Only the demo's Text page field may take the window's first focus (toolkit-showcase R31), so the demo's stepper must be able to opt out |
| 2026-12-31 | R28 | Super+Z undoes only what was typed since the last commit, step or set; acceptance added | The field's steps lasted until it lost the focus, so Super+Z after Enter or a step put old, mixed text over the new number, which leaving the field then committed |
| 2027-01-01 | All that name it | The stepper is called a number field, its class `NumberField`; behavior doesn't change | The user's decision: it ships as a whole control, a number field with up and down buttons, not only the buttons |
| 2027-01-01 | R42 | The smoke scripts leave out two moving boxes, `controls-progress` and `controls-slider-progress` | master's Slider section, which came in with the rebase, added the second, of the same bar |
| 2027-01-01 | R43 | `demo-nested.png` retaken, and `controls-progress` and `resized-controls-progress` move up in `demo-boxes.txt` | The Progress bar section's new bars make the Controls page longer: the scroll bar's thumb is shorter, and the page scrolls further to the section's heading |
| 2027-01-01 | R43 | `demo-nested.png` and `demo-compact-pop-up.png` retaken | Controls lists the Number field section: the sidebar's row and the compact pop-up's item move what follows them down, and the longer page has a shorter scroll bar thumb |
| 2027-01-01 | R43 | Smoke `demo-slider-open.png` retaken | Controls lists the Number field section: its sidebar row moves `Tooltip` and what follows it down |
| 2027-01-01 | R43 | Smoke `demo-slider-before.png` and `demo-slider.png` retaken | The Number field row in the sidebar, and the Progress bar section's new bars, which take the place of the Tooltip section in view below Pop-up menu |
| 2027-01-01 | R43 | Smoke `demo-slider-closed.png` and `demo-pointer-open.png` retaken | The Progress bar section's new bars show below Pop-up menu in place of the Tooltip section; the running bar, which the smoke test leaves out (R42), is elsewhere in its run |
| 2027-01-01 | R32 | A click on the disabled default button answers nothing, also one already on its way | The button's hook answered with the text the app's own check had refused |
| 2027-01-01 | R43 | `demo-nested.png` and smoke `demo-slider-before.png` and `demo-slider.png` retaken; smoke `demo-slider-closed.png` and `demo-pointer-open.png` are master's again | The rebase joined master's tick mark sliders with the Number field section: `demo-slider-before.png` and `demo-slider.png` show both, and the longer Controls page has a shorter scroll bar thumb. The longer Slider section puts the progress bars out of view in the other two, so this task no longer changes them |
| 2027-01-01 | Constraints | Switches, checkboxes, radio groups and the divider are no longer said to change in the worker | `controls-state-in-app-part-1`, which came in with the rebase, moved their state to the app |
