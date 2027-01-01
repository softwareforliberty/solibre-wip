# Design: basic-widgets

Paths under `toolkit/` are in `src/libraries/org.solibre.toolkit/`, and those
under `demo/` in `src/applications/org.solibre.demo/`.

## Kind of software

A library, the toolkit, and a desktop app that shows it, the demo. Both keep
the layers they have: toolkit `core/` (no public class but the four plain
headers), `api/` (the public classes) and `include/` (the public headers);
demo `core/` (no toolkit) and `pages/`.

## Approach

Each part is a public class in `api/`, composed from boxes, texts, fields and
buttons as `SearchField` and `Switch` are. Whatever can be decided without a
node, such as rounding, reading typed text, a percentage's text or whether a
step changes the value, is in three pure core modules. The two dialogs share
one private frame with today's dialogs. New looks stay in the new widgets'
files, and every demo section gets its own file.

Alternatives:

- **Changing `ProgressBar`'s members freely:** breaks ADR 0016. It keeps two
  pointers, one of which now points to a private state object.
- **A second class for a determinate bar:** the spec has one class (R5).
- **A virtual hook on `Dialog`, or a longer `DialogMaker::Open`:** both are
  compiled into apps through `PromptDialog<T>`, so both break Q1.
- **Public "content" for every dialog:** more API than R30 and R35 ask for.
- **Building the number field on `slider_model`:** see
  [Number field model](#number-field-model).
- **`Window::OnKey` for the number field's keys:** a field's own keys come first,
  and R23 keeps them from `OnKey`; the focus key taker does both (source:
  research/field-keys.md).

No decision here is hard to reverse, surprising and a real choice at once, so
there is no new decision record. ADRs 0016, 0024, 0032 and 0039 shape it.

## Components

### Decimals

- **Job:** the one rounding rule: a number as a whole count of
  10^-places; from a double by its shortest decimal digits, halves away from
  zero; to text with exactly its places, never `-0`; and from typed text by
  the spec's Numbers, too large a number becoming one more than the largest
  count, so that it is outside every range.
- **Depends on:** the standard library.
- **Interface:** `Decimal{count, places}`; `RoundTo(double, places)`,
  `ParseDecimal(text, places) -> optional<Decimal>`, `TextOf(Decimal)`,
  `ValueOf(Decimal) -> double`. The largest count, 10^9 × 10^6, is below
  2^53, so every count is an exact double.
- **Entry points:** `toolkit/core/decimals.h`.

### Progress share

- **Job:** what a progress value means: whether it is valid (R5), its
  thousandths for the bar (R6), and its percentage text (R9), capped below 100
  for a value below 1.
- **Depends on:** Decimals.
- **Interface:** `IsShare(double)`, `Thousandths(double)`,
  `PercentageText(double, places)`, `WidestPercentage(places)`.
- **Entry points:** `toolkit/core/progress_share.h`.

### Number field model

- **Job:** a number field's range, value and typed text, and every rule of R20 to
  R27 that needs no node.
- **Depends on:** Decimals.
- **Interface:** `NumberFieldModel`: `SetRange(least, greatest, step, places)` and
  `SetValue(double)`, each refusing by Limits; `Value()`, which reads typed
  text (R26); `Text()`; `Typed(text)`; `Commit()` and `Step(direction)`, each
  returning whether the value differs from the one committed before the call,
  which `SetRange` and `SetValue` also set (R25);
  `CanStep(direction)` (R24).
- **Entry points:** `toolkit/core/number_field_model.h`.

`canvas-slider`'s `SliderModel` snaps to whole steps counted from the minimum,
refuses an empty range, and owns a drag and its own keys; it has no places and
no typed text. The number field snaps to nothing, allows least equal to greatest,
and rounds to places. The two share only `std::clamp`, so neither copies the
other and nothing needs merging once both are in master. That branch also has
a gate rule that lets only the slider include `slider_model.h`.

### ProgressBar

- **Job:** R5 to R10.
- **Depends on:** Progress share, `core/looks`, `core/edits`, `Parts`.
- **Interface:** gains `SetValue(std::optional<double>)`, `Value()`,
  `SetPercentageShown(bool)` and `SetPercentagePlaces(int)`.
- **Entry points:** `<solibre/toolkit/progress_bar.h>`.

Its root becomes a row of role `progress` with no fill, holding the track,
which has today's fill, bar and rest. Without the label the track stretches to
the root, so size and pixels are as today. With it the root centers its
children: the track is 6 high, and after a gap of 8 comes a cell that never
shrinks. The cell holds an invisible, unnamed text, `WidestPercentage`, which
gives the cell its width and height, and over it the percentage, aligned to
the end (R10).

A value stops the bar's animation and shares the track out by grow,
thousandths against the rest; clearing it restores 3 to 7 and the animation.

**Layout (Q1):** the private members go from two `unique_ptr<Box>` to
`unique_ptr<Box>` and `unique_ptr<State>`; the constructor and destructor are
already out of line. A `static_assert` in `progress_bar.cc` holds the size at
`Widget` plus two pointers. The other existing public classes gain no member
and no virtual; `Dialog` gains only a friend declaration and a reworded
comment ([Dialog frame](#dialog-frame)).

### Content slot

- **Job:** one replaceable content widget in a box of its own, hidden or
  shown as one (R11, R16, R19).
- **Depends on:** `core/edits`, `Parts`.
- **Interface:** `ContentSlot`: `Box()`, `Set(widget)`, which gives an error
  and keeps the old content when the scene refuses the new, `Hide(bool)`.
- **Entry points:** `toolkit/api/content_slot.h`, private to the toolkit.

### Turn's changes

- **Job:** the count of the messages the next transaction holds, which the
  scene limits to 4,096 (toolkit-demo R56). A node that leaves its window
  takes back exactly what it added to it and was not sent, so that content
  rebuilt many times in a turn, as a collapsible section's header is, counts
  once. A group's focus move, a scroll and a focus request keep their own
  counts, each taken back when the node that asks or the node it names
  leaves. A turn that sends nothing starts the count again, for nothing it
  counted is then owed.
- **Depends on:** the node model.
- **Interface:** `PendingChanges::Add(more, counted)` and `Drop(counted)`,
  where `counted` is the `CountedChanges` that whatever may be dropped unsent
  keeps: a node, a focus move, a scroll or a focus request.
  `NodeState::RecordRoom` is the one rule for what a node's record costs.
  `Reset` starts a new transaction, so nothing added to an earlier one is
  taken back: the nodes of a window that closes are left out of a transaction
  unsent.
- **Entry points:** `toolkit/core/window_model.h`, private to the toolkit.

### GroupBox

- **Job:** R11 to R14.
- **Depends on:** Content slot, `Parts`.
- **Interface:** `static Make(title)`, which gives an error for a refused
  title; `SetTitle`, `Title`, the title being a `std::optional<std::string>`
  in all three; `SetContent(unique_ptr<W>) ->
  std::expected<std::reference_wrapper<W>, Error>`, through
  `detail::AsPlaced` as the toolkit's other `SetContent` calls.
- **Entry points:** `<solibre/toolkit/group_box.h>`.

A column of the title, in a row hidden while there is none (R12), and the
bordered slot, which grows. The root is the `group` node, and takes the title
as its name through `edit::SetButtonLabel`, which gives way to `SetLabel`
(R13).

### CollapsibleSection

- **Job:** R15 to R19.
- **Depends on:** Content slot, `api/sidebar_parts.h` for the header's look.
- **Interface:** `static Make(application, title)`; `SetTitle`, `Title`,
  `SetContent` as `GroupBox`'s, `SetExpanded(bool)`, `IsExpanded()`,
  `OnToggled(function<void(bool)>)`.
- **Entry points:** `<solibre/toolkit/collapsible_section.h>`.

A column of a row button and the slot. A change of state or title rebuilds the
button's content with the other chevron and renames it (R18). The button is a
focus node, so the ring setting covers it and not the content (R4).

### Number field

- **Job:** R20 to R29: passing the field's and the buttons' events to the
  Number field model, and showing what it says.
- **Depends on:** Number field model, `TextField`, `Button`, `Parts`.
- **Interface:** `NumberFieldRange{least, greatest, step, places}`;
  `SetRange(NumberFieldRange)`, `SetValue(double)`, `Value()`, `Focus()`,
  `SetFirstFocus(bool)` (passed to the field, as `SearchField` does),
  `OnChanged(function<void(double)>)`.
- **Entry points:** `<solibre/toolkit/number_field.h>`.

A row of the field and a column of two buttons. The field is the input node,
so a linked label names and focuses it, and it is the one Tab stop
(`Parts::SetFocusStop`). `Widget::SetLabel` names a widget's root today, so
`WidgetNode` gains `SetNameNode`, the root unless set, which `SetLabel` edits;
only the number field sets it, and every other widget's name stays where it
is (R29). The field joins no undo stack, and on every commit, step and set
the number field drops the typing steps its text field holds (R28):
`Parts::ForgetTyping`, through `NodeState::ForgetTyping` and
`WindowEvents::ForgetTyping`, does to them what losing the focus does, while
the field stays. Only the number field calls it.

### Dialog frame

- **Job:** the one place that opens a dialog's window and puts its text,
  content and buttons in the card, and that closes it once.
- **Depends on:** `card_layout`, `CoreAccess`, `Application`.
- **Interface:** `DialogState`, moved out of `dialog.cc`, and
  `DialogFrame::Open(application, dialog, owner, title, text, shape)`. The
  shape is the buttons, an optional content widget that goes between the text
  and the buttons, the height, and whether there is a close button. It also
  says whether the one button is both cancel and default (`message`, for
  `MessageDialog`), and whether there may be none (`may_be_buttonless`, for
  the progress dialog).
  `DialogState` keeps the text's label and the buttons, which a dialog
  reaches only through its `SetText(text)`, which passes on the label's
  refusal, and `EnableButton(index, bool)`.
- **Entry points:** `toolkit/api/dialog_frame.h`, private to the toolkit.

`DialogMaker::Open` keeps its signature and passes today's shape: no content,
160 high, a close button. `DialogState` gains two optional hooks, one for a
button press and one for a way out, which `PromptDialog` and `MessageDialog`
leave unset, so theirs behave as today (R40). It also gains `Finish(then)`:
close once, then run `then` in a later turn, which `Answer` now uses. A
button that `EnableButton` disabled takes no press, by a click or by Enter
(R32), whether or not it could be drawn disabled. The progress
dialog's exceptions are thus its own hooks and shape, never a branch on the
kind of dialog in the frame.

**`Dialog`'s documented contract:** its comment in `dialog.h` gives every
dialog a size of 420 × 160, keys and an answer that closes it, which the new
dialogs don't all keep. Those rules move, unchanged, to the comments of
`PromptDialog` and `MessageDialog`; `Dialog`'s keeps what all four share: its
owner and stacking, its text, that it can't be resized, who owns it, `Raise`,
`Close` and `Handle`. Only comments change, so Q1 holds.

### InputDialog

- **Job:** R30 to R34.
- **Depends on:** Dialog frame, `TextField`.
- **Interface:** `InputDialogOptions`; `static Show(application, owner, title,
  text, options)`; `OnAnswer(function<void(optional<string>)>)`. The options:
  - `std::string start`, empty as a field's text may be;
  - `std::optional<std::string> placeholder`;
  - `std::optional<int> max_length`, `TextField`'s own when none;
  - `std::function<bool(const std::string &)> check`, empty for every text;
  - `std::string ok = "OK"` and `std::string cancel = "Cancel"`, as
    `MessageDialog`'s button has a default.
- **Entry points:** `<solibre/toolkit/input_dialog.h>`.

The answer takes the field's text at the press, since the field is gone when
the handler runs. The field's `OnSubmitted` presses the default button (R33).

### ProgressDialog

- **Job:** R35 to R39.
- **Depends on:** Dialog frame, ProgressBar.
- **Interface:** `ProgressDialogOptions`; `static Show(...)` as above;
  `SetText(string)`, `SetValue(optional<double>)`,
  `OnCanceled(function<void()>)`, `OnClosed(function<void()>)`. The options:
  - `std::optional<std::string> cancel_title`, none for no cancel button;
  - `std::optional<double> value`, none for an indeterminate bar;
  - `std::optional<int> percentage_places`, none for no percentage label;
  - `bool closeable = false`.
- **Entry points:** `<solibre/toolkit/progress_dialog.h>`.

Its button hook disables the button and posts the cancel handler once, leaving
the window open. Its way-out hook tells Escape from the close button and the
owner closing, as R37 to R39 do. Without a close button the display offers
none, and Super+W does nothing. `Show` checks every option before it opens a
window.

### Demo

- **Job:** R41 to R43.
- **Depends on:** the public toolkit; `demo/core` on nothing of it.
- **Interface:** `demo/pages/` gains `progress_section`, `number_field_section`,
  `group_box_section`, `collapsible_section`, `input_dialog_section` and
  `progress_dialog_section`, each with one `Add…` function its page calls in
  the order of the spec's Demo sections. `demo/core/demo_work.h` holds the
  pretend work: `Start`, `Tick`, `Cancel`, `Share`, `Caption`.
- **Entry points:** each section's header; `demo_work.h`.

The Progress bar section leaves `controls_page.cc` for its own file. A work
outlives its dialog: the section owns it and the dialog's handle, and shows a
new dialog at the work's share when the button is clicked again, or starts
afresh after a cancel or a finish. Each tick comes from `Application::After`
and does nothing once the page's window has closed.

**Moving parts (R42).** The smoke scripts leave out only the boxes
`controls-progress` and `controls-slider-progress`, and expect what is in them
to move. `test_demo_boxes.cc` takes both from the track holding the animated
bar, not from the last `progress.track` on the page, which would be a still
bar. The lookup changes no line of `demo-boxes.txt`; the sections added to the
page change some by its length, and the scripts, which read every place from
that file, don't change. The indeterminate bar stays first in its section, so
the click on its sidebar row still brings it into view, and new child rows
come after `Progress bar`, so its row stays put.

## Boundary types

- **App to toolkit:** doubles, strings and the option structs above. Doubles
  become `Decimal` in Number field model and Progress share, and nowhere else.
- **Toolkit to worker:** existing node properties only: grow shares, texts,
  `enabled`, hidden boxes and the existing animation. No value crosses (R1).
- **Worker to toolkit:** clicks, edits, submits, focus changes and keys, as
  today.

## Flows

- **Typing and committing (R21, R24 to R26):** edit → `Typed` → buttons
  enabled by `CanStep`. Submit or focus loss → `Commit` → field and buttons
  refreshed → handler if it returned true.
- **Stepping (R22, R23):** a button's click, or plain Up or Down in the focus
  key taker (press and repeat), → `Step`, which commits first → refresh →
  handler at most once. The taker claims the release too, so `OnKey` hears
  nothing, and claims no key that has a modifier.
- **Toggling (R16, R17):** header click → slot hidden or shown → header
  rebuilt → handler. `SetExpanded` does the same without the handler.
- **Answering an input dialog (R32, R33):** submit, Enter or the default
  button → nothing while the check says no → text taken → `Finish` → handler.
- **Canceling and closing progress (R37 to R39):** the button, or Escape with
  one → button disabled → cancel handler posted. A permitted close or the
  owner's → `Finish` → closed handler.
- **A replaced worker (R3):** nothing new: every part is ordinary nodes, which
  the window model sends again.

## State and concurrency

Everything runs on the app's event loop thread. The widget owns its state: the
model in Number field, value, label setting and places in ProgressBar's state,
expansion in CollapsibleSection. A handler is called last, after the widget is
consistent, since it may set the value or destroy the widget. A dialog's
window owns the dialog, as today; posted handlers are copies and touch no
dialog. The demo's works belong to their sections, on the same thread.

## Errors

Setters and `Make` return `std::expected<…, Error>`: `kOutOfRange` for a
refusal, decided before anything changes. `Show` passes on the window's
errors, as `PromptDialog::Show` does, and then nothing is shown. Text that is
no number is no error: the field goes back to the value (R21). The demo passes
a failed build of a section on as its pages do today.

## Dependencies

None new. The one guide is C++.

## Shared files

The files both this task and `canvas-slider` change, from the diff of its
branch:

| Part | Files both change | What this task changes there |
| --- | --- | --- |
| Every part | `Makefile`, `toolkit/docs/reference.md`, `toolkit/docs/how-to.md`, `GLOSSARY.md`, `docs/README.md`, gui.md, the specs of toolkit-demo, toolkit-showcase and spreadsheet | lines added, in the last batch where possible |
| The new widgets | `toolkit/include/solibre/toolkit/toolkit.h` | includes each of the five new public headers |
| ProgressBar | `toolkit/core/looks.*` | the root's and the track's look |
| Number field | `toolkit/core/widget_node.*`, `toolkit/tests/core/test_widget_node.cc`, `toolkit/tests/api/test_widget.cc` | `SetNameNode`, and its tests |
| Demo | `demo/core/pages.cc`, `demo/pages/controls_page.*`, `demo/docs/reference.md`, `test_pages.cc`, `test_demo_boxes.cc`, `tests/smoke/references/demo-boxes.txt` | a row per section; calls to the section files; the box lookup and its line |

`canvas-slider` leaves `dialog.cc`, `dialog.h`, `progress_bar.*`,
`api/widget.cc`, where `SetLabel` changes by a line, and the specs of
toolkit-parts and toolkit-polish alone. It changes the existing reference
images `demo-compact-pop-up.png`, `demo-icons-images.png` and
`demo-nested.png` in the display's `tests/references/`, and adds
`demo-slider*.png` and `demo-pointer*.png` to `tests/smoke/references/`;
those that show this task's new rows or sections are retaken after the
rebase (R43). `widget.h` and `toolkit.map` don't change
here: the map exports `solibre::toolkit::*` by pattern, and `Parts` reaches
the private nodes. Conflicts are settled at the rebase before the images are
taken.

## Earlier specs

Besides the parts R46 names, one more gains a `Now: basic-widgets` line:
toolkit-demo's Accessibility roles, where a widget's label is its text or
placeholder. A section's header is named `Collapse <title>` or
`Expand <title>` (R18), a number field's buttons `Increase` and `Decrease` (R29),
and an input dialog's field the dialog's text (R34).

The `Now: basic-widgets` line that R46 gives the `Dialog` row of the
spreadsheet spec also names `InputDialog` and `ProgressDialog` as subclasses
of `Dialog` with sizes of their own, since that row says 420 × 160 and names
only two.

## Testing

- **Core:** `test_decimals`, `test_progress_share`, `test_number_field_model` and
  the demo's `test_demo_work`, with tables for Numbers, Limits, R9 and the
  acceptance examples.
- **API:** one test file per part, checking the nodes sent and the handlers
  called; `test_structure.cc`'s progress bar test follows the new root, and
  the existing dialog tests pass unchanged, which shows R40.
- **With the real worker** (`tests/integration`): R1, R3, the keys of R21 to
  R23 and R33, and R45's cases of a focus key taker, keypad Enter and a
  dialog's field.
- **Render:** each look, light and dark, and R7's window that draws no frame.
- **Demo:** the coverage test opens the two new dialogs. `test_demo_boxes.cc`
  also checks that exactly one node of the Controls page is animated and is in
  `controls-progress` (R42).
- **ABI (Q1):** no tool in the build compares ABIs. The `static_assert`, the
  unchanged `DialogMaker::Open` signature and the review of public headers
  check it. Once, before the merge, the demo built at d5d433e9 is run against
  the new library.
- **By hand:** Q3.

Each new API or render test needs its `TEST_SUBJECT_…` line in the Makefile;
sources are found by wildcard.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Number field, CollapsibleSection; integration tests |
| R2 | every widget; `core/looks` |
| R3 | every widget, through the window model |
| R4 | every widget; Content slot; Number field's input node |
| R5 | ProgressBar, Progress share |
| R6 | ProgressBar, Progress share |
| R7 | ProgressBar |
| R8 | ProgressBar |
| R9 | Progress share, Decimals |
| R10 | ProgressBar, Progress share |
| R11 | GroupBox, Content slot |
| R12 | GroupBox |
| R13 | GroupBox |
| R14 | GroupBox |
| R15 | CollapsibleSection |
| R16 | CollapsibleSection, Content slot |
| R17 | CollapsibleSection |
| R18 | CollapsibleSection |
| R19 | CollapsibleSection, Content slot |
| R20 | Number field model, Decimals, Number field |
| R21 | Number field, Number field model, Decimals |
| R22 | Number field, Number field model |
| R23 | Number field |
| R24 | Number field model, Number field |
| R25 | Number field model, Number field |
| R26 | Number field model |
| R27 | Number field model |
| R28 | Number field |
| R29 | Number field, `WidgetNode` |
| R30 | InputDialog, Dialog frame |
| R31 | InputDialog |
| R32 | InputDialog, Dialog frame |
| R33 | InputDialog, Dialog frame |
| R34 | InputDialog |
| R35 | ProgressDialog, Dialog frame |
| R36 | ProgressDialog |
| R37 | ProgressDialog |
| R38 | ProgressDialog, Dialog frame |
| R39 | ProgressDialog, Dialog frame |
| R40 | Dialog frame |
| R41 | Demo |
| R42 | Demo; `test_demo_boxes.cc` |
| R43 | Demo; reference images |
| R44 | the docs of toolkit and demo |
| R45 | Testing |
| R46 | [Earlier specs](#earlier-specs) |
| Q1 | ProgressBar, Dialog frame |
| Q2 | Boundary rules |
| Q3 | every widget, Demo |

## Boundary rules

The gate's existing rules match by folder, so they cover every new file, and
no rule or breach is added or changed:

- Toolkit `core/` and `api/` include only what `toolkit-escape` allows, and
  public headers only what `toolkit-public-include` allows. An `api/` file
  therefore names its own keysyms, as `select.cc` does.
- Nothing below the toolkit includes it (`toolkit-below`), and only the core's
  edits read a node's own enabled setting (`toolkit-own-enabled`): the
  dialogs keep their own record of the buttons they disabled, and read no
  node's setting.
- `node-kinds` stays as it is, since no kind is added (R2).
- Demo `core/` includes only the standard library and its own headers, and
  `pages/` only the public toolkit and the demo (`app-include`).
- Apps reach a component only through its public header. The private ones,
  `content_slot.h` and `dialog_frame.h`, aren't under `include/`.

That the three new core modules include nothing of the node model isn't
enforced by a rule; it shows in review, and in their tests, which need no
window.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | Stepper, Parts | New private call `Parts::ForgetTyping`, by which the stepper drops its field's typing steps on every commit, step and set | R28: the steps otherwise bring old text back over the new number |
| 2026-12-31 | Stepper | `SetFirstFocus(bool)` added | The demo's stepper must not take the window's first focus (toolkit-showcase R31) |
| 2027-01-01 | Number field, Number field model | Renamed from the stepper, with its class, files and demo section | The user's decision (spec change log) |
| 2027-01-01 | Decimals | A number too large becomes one more than the largest count, not that count | The number field took a value beyond a limit of 1,000,000,000 at 6 places for the limit |
| 2027-01-01 | Input dialog | `check` is a `std::function`, not an optional one | An engaged optional holding an empty function was called, which ends a build without exceptions. This differs from ADR 0023's optional, as the toolkit already takes an empty function for none (`List::SetTypeAhead`, `PointerArea::OnPointer`) |
| 2027-01-01 | Turn's changes | A node that leaves unsent takes back what it added to the turn's count, and nothing once that transaction has gone | Rebuilt content filled the turn; taking back after a transaction had gone wrapped the count and froze every window's edits |
| 2027-01-01 | Turn's changes | A node the worker was told of takes back too, and a turn that sends nothing starts the count again | Changes never sent stayed counted: for ever after a window made and closed with nothing else sent |
| 2027-01-01 | Turn's changes | A focus move takes back its count when its group or option leaves | The rebase onto controls-state-in-app-part-1, whose focus moves the count did not cover |
| 2027-01-01 | Turn's changes | A scroll and a focus request take back their counts too; a scroll to a node is dropped when that node leaves | Round rebuild-4, architecture-reviewer 2: rebuilt content that asked each time still used up the turn, and a new node could take the departed node's id |
