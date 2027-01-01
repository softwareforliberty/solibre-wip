# How-to guides

Each guide does one task. They assume the [tutorial](tutorial.md).

## Show a long list

A `List` holds up to 1,000,000 rows of one height and builds only the rows
the user can see.

```cpp
auto &list = column.Add(std::make_unique<List>())->get();
(void)list.SetRowCount(1000);
(void)list.SetRowHeight(28);
list.SetRowBuilder([](std::uint32_t row) {
  return std::make_unique<Label>("Row " + std::to_string(row + 1));
});
```

The scene worker says which rows it wants; the list calls the builder for
each and drops the rows that scroll away. Make `grow` 1 (`SetGrow(1)`) so the
list takes the rest of the window.

## Scroll a list to a row, or focus a field

`List::ScrollTo(row)` scrolls the least that shows the row, and gives
`kOutOfRange` for a row at or past the count. `TextField::Focus()` asks for
the keyboard focus; it is applied once the change is committed, and a window
that has no keyboard focus yet keeps the request until it gains it, in place of
its first field. `SetFirstFocus(false)` keeps a field out of that first focus,
and `Window::ClearFocus()` takes the focus away.

```cpp
(void)list.ScrollTo(42);
field.SetFirstFocus(false);
field.OnFocusChanged([&](bool focused) { ring.SetOpacity(focused ? 1 : 0); });
window.ClearFocus();
```

## Tell a double click from a click

Give `OnClicked` a handler that takes a `Click`: its count and the modifier
keys held (`click.modifiers.Has(Modifier::kShift)`). The display worker
counts clicks from the times of the input events, so a busy app still sees a
fast double click as two clicks:

```cpp
button.OnClicked([&](Click click) {
  if (click.count == 1) {
    Select();
  } else if (click.count == 2) {
    Open();
  }
});
```

The first click arrives at once, as a count of 1, and the second as a 2
(counts go up to 255). A click is counted with the one before it when it is
on the same button and pressed within 500 ms of that one's press.

## Animate something

`Animate` runs a property from one value to another in the scene worker, so it
goes on while your app is busy. `ProgressBar` does this for you; for your own
widget, set a transition and change the property:

```cpp
(void)widget.SetTransition(
    Property::kOpacity, Duration::Milliseconds(std::chrono::milliseconds(200)),
    Easing::kEaseInOut);
(void)widget.SetOpacity(128);   // fades over 200 ms
```

Stop an animation with `StopAnimation`; the widget then shows its own value.
A window holds at most 256 transitions and animations.

## Add a switch

A `Switch` is a text and an on/off switch. The toolkit holds its state in your
app: it turns the switch over when it handles a click on it, and tells you
with `OnFlipped`. While your app is busy the switch waits, as a slider does;
the click is kept and applied.

```cpp
auto &dark = column.Add(std::make_unique<Switch>("Dark mode"))->get();
dark.OnFlipped([](bool on) { Apply(on); });
```

`IsOn()` already gives the new state when the handler runs. Set the state
yourself with `SetOn`; a click your app handles later acts on the state you
set, and a `SetOn` in the handler decides what is drawn, without running the
handler again. If your app was stopped while the user clicked a switch several
times, the handler runs once, for the state the clicks end in, and not at all
when that is the state it had. `Checkbox` and `RadioGroup` work the same
way.

## Add a slider

A `Slider` picks a number from a range. Make it, give it a step if only some
values count, and listen for what the user does:

```cpp
auto made = Slider::Make(0, 100, 40);
if (!made) {
  return;
}
auto &volume = column.Add(std::move(*made))->get();
(void)volume.SetStep(5);
volume.OnChanged([](double value) { SetVolume(value); });
```

Name it with a label linked to it (`SetFor`) or with `SetLabel`. The knob
moves only once your app has the event and has sent the new value, so while
the app is busy the slider waits, as typing does; the input is kept and
applied in order. To keep a value your app decides, call `SetValue` in the
handler: that value is the one drawn. For a vertical slider, pass
`Orientation::kVertical` to `Make` and give it a height.

For tick marks, call `SetTickMarks()`, which gives one every 10 percent of the
range, or say where they go:

```cpp
(void)volume.SetTickMarkInterval(25);     // every 25 of the slider's values
(void)volume.SetTickMarkPercentage(20);   // every fifth of the range
(void)volume.SetTickMarkCount(5);         // five, both ends counted
(void)volume.SetTickMarkValues({0, 10, 50, 100});
```

Each replaces the one before, and `RemoveTickMarks` takes them away. Change how
they look with these, each starting at its first value:

| Call | Values |
| --- | --- |
| `SetTickMarkSides` | `kOne` (below, or to the right), `kBoth` |
| `SetTickMarkLonger` | `kMiddleAndEnds`, `kMiddle`, `kNone` |
| `SetTickMarkDistance` | `k6`, `k8`, `k12`, `kNone` |
| `SetTickMarkBar` | `kCentered`, `kNotCentered` |
| `SetTickMarkColor` | `kStrong`, `kMedium`, `kFaint` |
| `SetTickMarkSize` | `kRegular`, `kCompact`, `kAiry` |
| `SetTickMarkThickness` | `k1`, `k2` |

Choose the look before the window is shown where you can. Once the marks
show, each choice sends all of them again, and a slider with many marks can
then fill one turn of the event loop with changes, so that a later choice is
refused with `Error::kTooManyChanges`.

A slider with marks is thicker than one without: 44 units by default, and from
26 to 52 with the choices (see the reference). A slider too short to hold marks
the closest distance apart leaves some out.

`SetLocksToTickMarks(true)` stops the knob at the marks' values only. Take care:
it also stops where a mark is left out for being close, so on a short slider the
knob can stop where no mark shows.

## Show progress with a bar

A `ProgressBar` with no value runs by itself, for work whose length you don't
know. Give it a value from 0 to 1 once you know how far the work has come, and
a percentage after it if the number helps:

```cpp
auto &bar = column.Add(std::make_unique<ProgressBar>())->get();
(void)bar.SetPercentagePlaces(1);
(void)bar.SetPercentageShown(true);
(void)bar.SetValue(done / static_cast<double>(total));
(void)bar.SetValue(std::nullopt);   // running again
```

A new value shows at once. The percentage keeps the same room for every value,
so the track doesn't change length, and shows nothing while there is no value.
Don't give a bar with a percentage a height below the label's line, about 20
units, or the text is cut.

## Group controls in a box

A `GroupBox` puts a title above a bordered box that holds one widget. Put a
`Column` in it for several controls:

```cpp
auto made = GroupBox::Make("Shipping");
if (!made) {
  return;
}
auto &group = column.Add(std::move(*made))->get();
auto &rows = group.SetContent(std::make_unique<Column>())->get();
(void)rows.SetGap(8);
```

The content stretches to the box's width. Pass `std::nullopt` for a box with no
title, and then give the group a name with `SetLabel`. Disabling the group box
disables everything in it.

## Add a section the user can collapse

A `CollapsibleSection` is a header over one widget, which the user shows and
hides:

```cpp
auto made = CollapsibleSection::Make(application, "Details");
if (!made) {
  return;
}
auto &details = column.Add(std::move(*made))->get();
(void)details.SetContent(std::make_unique<TextField>());
details.SetExpanded(false);
details.OnToggled([](bool expanded) { Remember(expanded); });
```

A collapsed section's content is hidden, not removed, so a field in it keeps
its text and caret. `OnToggled` runs only for the user's clicks and keys, not
for `SetExpanded`.

## Add a number field

A `NumberField` is a number in a text field with an up and a down button. Set
the whole range in one call, then the value:

```cpp
auto &width = column.Add(std::make_unique<NumberField>())->get();
(void)width.SetRange({.least = 0, .greatest = 10, .step = 0.5, .places = 1});
(void)width.SetValue(2.5);
width.OnChanged([&](double value) { Resize(value); });
```

Name it with a label linked to it (`SetFor`) or with `SetLabel`. The handler
runs when the user leaves a new value: on Enter, on leaving the field, or on a
step. It doesn't run while the user types. A click on a button elsewhere takes
no focus from the field, so it commits nothing; `Value()` there still gives
what a commit would make the typed text, so a dialog's `OK` handler can read it
safely.

A number field's changes don't join the window's undo stack. To make them
undoable, register the step from the handler, where you know what the number
changed, and keep the old value yourself:

```cpp
void Change(double to) {
  const double before = value;
  if (!window.UndoStack().Register("Width", [this, before] {
        (void)width.SetValue(before);   // calls no handler
        Change(before);                 // registers the step that redoes it
        return undo::UndoResult::kChanged;
      })) {
    return;
  }
  value = to;
}

width.OnChanged([this](double to) { Change(to); });
```

## Draw or drag with a pointer area

A `PointerArea` tells your app where it is pressed and dragged. Put what you
show in it, and act on each event:

```cpp
auto &area = column.Add(std::make_unique<PointerArea>())->get();
(void)area.SetContent(std::move(picture));
area.OnPointer([&](const PointerEvent &event) {
  switch (event.phase) {
    case PointerPhase::kPress:
      Begin(event.button, event.x, event.y);
      break;
    case PointerPhase::kDrag:
      Move(event.x, event.y);
      break;
    case PointerPhase::kRelease:
    case PointerPhase::kCancel:
      End();
      break;
  }
});
```

Every press is followed by one release or cancel. Places are in units from the
area's top left, and a drag that leaves the area gives places outside it, so
check them before you use them. The area draws nothing of its own: change
what it holds to show the result.

## Show and zoom a large image

An `Image` holds at most 2,048 pixels a side, so show a larger picture as
pieces, each an `Image`, placed edge to edge in a `Box` inside a two-way
`ScrollView` that keeps its center:

```cpp
auto &view = column.Add(std::make_unique<ScrollView>())->get();
(void)view.SetAxes(ScrollAxes::kBoth);
(void)view.SetKeepsCenter(true);
auto &board = view.SetContent(std::make_unique<Box>())->get();
auto &piece = board.Add(std::make_unique<Image>(app))->get();
(void)piece.SetPixels(pixels, 256, 256);
```

To zoom, resize and move each piece, and the box to the size of them all:

```cpp
const int side = 256 * times;
(void)board.SetWidth(Length::Units(side * columns));
(void)board.SetHeight(Length::Units(side * rows));
(void)piece.SetPosition(column * side, row * side);
(void)piece.SetWidth(Length::Units(side));
(void)piece.SetHeight(Length::Units(side));
```

A zoom sends no pixels, and each source pixel is drawn as a sharp square.
When the picture changes, call `SetPixels` on the pieces that changed only.
The user scrolls the view while your app is busy; the app is not told where
it is scrolled. To hear presses on the picture, put the box in a
`PointerArea`, and the area in the view: a place divided by the zoom is the
pixel pressed.

## Add a grid

A `Grid` shows cells of text that the scene worker selects, scrolls and edits
itself, so it answers keys and presses even while your app is busy. Give it a
size and the text of each cell you want shown, then listen for what the user
does, each handler being given the cell it happened on:

```cpp
auto &grid = column.Add(std::make_unique<Grid>(app))->get();
grid.SetSize(1000, 26);
grid.SetCell(0, 0, "Total", CellKind::kStart);
grid.OnCommit([](Cell cell, const GridCommit &commit) { Store(cell, commit); });
```

A window holds one grid; a second `Add` gives `kLimit`.

The grid edits its own cells. F2, a press of count 2 or typing on the selected
cell opens an edit in the grid's cell editor, which the grid makes, styles as
the cell, grows to its text up to the edge of the cell area and keeps in the
window: you make no field. Handle the edit with
`OnStartEdit`, `OnPending`, `OnCommit`, `OnCancel` and `OnClear`, and set the
cell from the commit. To open one yourself, call
`grid.OpenEdit(row, column, EditPlace::kCell, text)`.

To edit in a second field too, such as a formula bar, link it:

```cpp
auto &bar = row.Add(std::make_unique<TextField>(app))->get();
grid.SetLinkedField(bar);
```

The grid keeps the linked field and the cell editor showing the same text
while an edit is open, whichever one the user types in. A press on the linked
field starts the edit there, and `OnStartEdit` and `OnOpened` are given
`EditPlace::kLinkedField`. What the linked field shows while no edit is open is
yours to set, such as the selected cell's input, from `OnSelected`. The cells you set in
a turn go as one group, and the next waits until the worker has answered it;
when the answer is a refusal, `OnRefused` runs and the cells go again with
the next cells you set, and `OnHeld` runs when it takes them.

## Follow and set the variant

`CurrentVariant()` gives the variant the screen is in, and `OnVariant` runs at
each change. Only an app that holds the theme right (System Settings, by its
manifest) is told the variant, and only it may set one:

```cpp
app.OnVariant([&](Variant variant) { dark.SetOn(variant == Variant::kDark); });
if (const auto sent = app.SetVariant(Variant::kDark); !sent) {
  // sent.error() == Error::kNotPermitted without the theme right.
}
```

`SetVariant` is sent with the turn's other changes. `Connect` returns knowing
the variant, so make the window from `CurrentVariant()`.

## Amend an edit

`TextField::OnEdited` runs after each edit with the field's text, and gives
nothing to let it stand or the text the field is to hold instead:

```cpp
digits.OnEdited([](const std::string &text) -> std::optional<std::string> {
  std::string kept;
  for (char c : text) { if (c >= '0' && c <= '9') kept += c; }
  if (kept == text) { return std::nullopt; }
  return kept;
});
```

An amendment that would break a rule, such as a text over the field's maximum
length, is dropped and the edit stands.

## Keep work off the event loop

While a callback runs, the window's app is busy. The scene worker keeps the
window responding (it redraws, scrolls, blinks the caret and animates), but a
callback that blocks for 5 seconds makes the window show as not responding.
Do slow work on another thread and bring the result back with `Post`:

```cpp
std::thread worker([&application] {
  const auto result = Slow();
  application.Post([result] { /* use result on the event loop */ });
});
const int status = application.Run();
worker.join();
return status;
```

Join the thread after `Run` returns, and before the `Application` goes: a
`Post` from a thread that outlives it touches a dead object.

`Post` is the one call that may be made from any thread. `After(delay, fn)`
runs a function on the event loop once the delay has passed.

## Watch a descriptor something else owns

`Watch(descriptor, handler)` also takes a plain `int`, such as the config
library's `EventFd()`: the descriptor stays open, and its owner closes it after
the watch is destroyed. The handler runs once in each turn the descriptor is
readable, and the app adds no timer.

## Decide whether a window closes

```cpp
window->get().OnClose([] { return Saved(); });   // false keeps the window
```

With no handler the window closes. `Window::Close` closes it without asking.

## Show and edit a text of any size

A `TextArea` is made with the `Application`, set a text, and told of each edit
the scene worker made, since the worker does the editing:

```cpp
auto area = std::make_unique<TextArea>(application);
area->OnEdited([&](std::size_t start, std::size_t end, const AreaText &text) {
  // The bytes [start, end) of the text before this edit became `text`;
  // area->Text() already holds the result.
});
area->OnRefused([](AreaRefusal reason) { /* kNoMemory */ });
area->OnHeld([] { /* the worker holds the text SetText gave */ });
const auto set = area->SetText(contents);   // kTextInvalid if not text
```

`SetText` checks the text once and gives the `AreaText` that `Text()` becomes
when the worker answers; until then `Text()` is as it was. Read an `AreaText`
chunk by chunk with `ForEachChunk` rather than copying a large text, and keep
a handle for as long as you need the bytes.

`Caret()` gives the caret's line and column (from 1, in code points), the
code points selected and the text's line count, and `OnCaretChanged` runs
after each change of any of them, with the values as of the change:

```cpp
area->OnCaretChanged([&](const TextAreaCaret &caret) {
  position.SetText("Ln " + std::to_string(caret.line) + ", Col " +
                   std::to_string(caret.column));
});
```

## Add a status bar

A `StatusBar` made with no style is full-width and small, 22 units high: a
row you fill with the widgets you choose, as you fill a `Toolbar`. Give a
growing label centered alignment to center something, and put a growing
widget before another to place it at the trailing edge:

```cpp
auto bar = std::make_unique<StatusBar>(application);
auto &text = bar->Add(std::make_unique<Label>("3 items"))->get();
(void)text.SetGrow(1);
(void)text.SetAlign(TextAlign::kCentre);
column.Add(std::move(bar));
```

A full-width bar is as wide as the widget it ends, so where you add it picks
its width. The bar asks for no width of its own, so give its parent the
width: a parent sized to its content does not widen for the bar's widgets.
There are two placements.

Beside a sidebar, add the bar as the last child of the split view's content
pane. It spans the content pane, and the sidebar pane runs the window's full
height beside it, as in Files:

```cpp
auto &page = split.SetContent(std::make_unique<Column>())->get();
page.Add(std::make_unique<StatusBar>(application));
```

Across the window, add the bar to the window's own column after the split
view, or after the content when there is no split view. It spans the whole
window, under the sidebar pane too, as in Spreadsheet:

```cpp
auto &column = window.SetContent(std::make_unique<Column>())->get();
column.Add(std::move(split));
column.Add(std::make_unique<StatusBar>(application));
```

`StatusBarStyle::FullWidth(StatusBarSize::kLarge)` makes a bar 32 units high.
The size and style are fixed for the bar's life. A bar's text is in
`font.body`, which fits the small size; a `Button`, `Select` or text field is
taller than it, so put labels, links, separators and small images in a bar.

`ShowMessage(text, duration)` hides the bar's widgets and shows the text in
their place, one line, until the message ends, and they come back. For one
text over the bottom leading corner of the content, with no room of its own
in the layout, make the bar short:

```cpp
StatusBar shortbar(application, StatusBarStyle::Short());
(void)shortbar.SetText("Search: cat");
```

A short bar holds no widgets (`Add` gives `kOutOfRange`) and hides while it has
no text and no message. `SetShown(false)` hides either style, and takes no
room, until `SetShown(true)`.

## Link a label to a control

`Label::SetFor(control)` names the control the label is for. The label dims
with the control, a click on the label focuses it (and flips a `Checkbox` or a
`Switch`), and the label's text is the control's accessible name unless you
give one with `SetLabel`:

```cpp
auto &name = row.Add(std::make_unique<Label>("Name"))->get();
auto &field = row.Add(std::make_unique<TextField>())->get();
(void)name.SetFor(field);
```

`SetFor` on a `Label` gives `kOutOfRange`; `ClearFor()` ends the link, and so
does destroying either end. A control may have several linked labels.

## Disable a whole group

`SetEnabled(false)` on a container disables everything below it: each widget
draws its disabled look and takes no input. `IsEnabledInWindow()` says whether
a widget and all its ancestors are enabled. Enabling the container again gives
each widget back its own setting, so a checkbox you disabled yourself stays
disabled.

## Show a check mark on a menu item

The first `SetChecked` makes a menu item checkable, and every item of its menu
then keeps a check gutter before its title. Picking an item changes nothing by
itself: set the mark from the handler.

```cpp
auto &item = menu.AddItem("Status Bar", "")->get();
(void)item.SetChecked(true);
item.OnPicked([&item, &bar] {
  const bool show = !item.IsChecked();
  (void)item.SetChecked(show);
  bar.SetShown(show);
});
```

`PopUpMenu::SetChecked(index, checked)` does the same for a pop-up menu's
items.

## Round only some corners, or border only some edges

A container's `SetCorners` and `SetBorderEdges` take one flag for each corner
or edge, all on until you set them. A corner that is off is square, its fill
and border included; an edge that is off has no border:

```cpp
(void)box.SetRadius(Metric::Units(12));
(void)box.SetCorners({.top_left = true, .top_right = true,
                      .bottom_right = false, .bottom_left = false});
(void)box.SetBorder("line", 1);
(void)box.SetBorderEdges({.top = true, .right = true,
                          .bottom = false, .left = false});
```

The border follows a rounded corner's curve only when both edges that meet
there are on. A focus ring around the container is rounded at the corners that
are rounded and square at the others.

## Turn a focus ring off

Every widget has a focus ring setting, on by default. `SetFocusRing(false)`
draws no ring while the widget has focus, and changes nothing else: it still
takes focus by Tab, click and linked label. Turn it off only where something
else shows focus, as a text area's caret does in a text editor, because a
widget with no ring and no other mark leaves the keyboard user lost:

```cpp
(void)document_area.SetFocusRing(false);
```

The setting covers each place the widget's own focus lands, such as a
`RadioGroup`'s options or a `TabView`'s tabs, and never a widget you put inside
it. A grid draws its selected cell's outline as its focus indicator and no
ring, whatever the setting.

## Open a document in another app

```cpp
application.OnOpen([&](const std::string &path) { Open(path); });
if (application.StartedToOpen()) { /* an open waits: make no window of your own */ }
const auto asked = application.OpenDocument("/home/user/notes.txt");
```

`OnOpen` is given the paths that came before it was set, up to 8. A window
that should come to the front when its document is already open calls
`Window::Raise`.

## Show a dialog

```cpp
auto asked = PromptDialog<bool>::Show(
    application, std::ref(window), "Delete", "Delete this item?",
    {{.title = "Cancel", .role = ButtonRole::kCancel, .value = std::nullopt},
     {.title = "Delete", .role = ButtonRole::kDestructive, .value = true}});
if (asked) {
  handle = asked->get().Handle();
  asked->get().OnAnswer([&](const std::optional<bool> &answer) {
    if (answer) Delete();
  });
}
```

The dialog is the window's: it is kept above it and closes when `window`
closes, and when the user answers, after which `OnAnswer` runs in a later
turn with the value of the button pressed, or none for the cancel button and
for Escape. `MessageDialog::Show` tells something with one button. A refused
dialog (`kNotConnected`, or the display's error) is never shown and calls no
handler. Keep the `Handle()` rather than a reference: `handle.Raise()` brings
the dialog back to the front while it is open, and does nothing once it has
gone.

## Ask for a line of text

`InputDialog` asks for one line of text. Its options give a starting text, a
placeholder, a maximum length, the buttons' words and a check:

```cpp
auto asked = InputDialog::Show(
    application, std::ref(window), "Rename", "What should it be called?",
    {.start = name,
     .check = [](const std::string &text) { return !text.empty(); },
     .ok = "Rename"});
if (asked) {
  asked->get().OnAnswer([&](const std::optional<std::string> &answer) {
    if (answer) Rename(*answer);
  });
}
```

While the check says no, the default button is disabled and Enter does nothing.
The answer is none for the cancel button, Escape, the close button and the
owner closing. An option outside its limits gives `kOutOfRange` and shows
nothing.

## Show the progress of some work

`ProgressDialog` shows a text and a progress bar, with a cancel button when you
give its text. Keep the `Handle()`, and reach the dialog only while it is open:

```cpp
auto shown = ProgressDialog::Show(
    application, std::ref(window), "Copying", "Copying the files.",
    {.cancel_title = "Cancel", .value = 0.0, .percentage_places = 0,
     .closeable = true});
if (shown) {
  handle = shown->get().Handle();
  dialog = &shown->get();
  dialog->OnCanceled([&] { work.Cancel(); handle.Close(); });
}

// As the work goes on:
if (handle.IsOpen()) {
  (void)dialog->SetValue(work.Share());
}
// When it ends:
handle.Close();
```

The user may close the dialog, or its owner may close, while the work runs, so
check `IsOpen()` before you touch `dialog` again. Closing stops no work: call
`Show` again, with the work's value, to show it once more.

Make a dialog closeable only if your app has a way to show it again, such as a
button or a menu item, since a closed dialog leaves the work going out of
sight with nothing to cancel it by. Without `closeable` the dialog has no close
button.

A dialog shows at once. To show none for quick work, wait before showing it,
and show it only if the work still runs:

```cpp
application.After(std::chrono::milliseconds(500), [&] {
  if (work.Running()) Open();
});
```

## Undo and redo

```cpp
undo::UndoStack &stack = window.UndoStack();  // the window's own, made now
auto edit = application.AddMenu("Edit");
AddUndoItems(application, edit->get());      // Undo and Redo

void Change(int to) {
  const int before = count;
  // Register first: nothing changes when the stack can't hold the step.
  if (!window.UndoStack().Register("Count", [this, before] {
        Change(before);                      // registers the step that redoes it
        return undo::UndoResult::kChanged;
      })) {
    return;
  }
  count = to;
}
```

A step is a callable that reverses one change and gives `UndoResult::kChanged`,
or `kNothing` when it found nothing to reverse, which drops the step. While
Undo or Redo runs, the reversal registers the step that reverses it. The
fields and text areas of a window with a stack join it by themselves, each run
of typing one step. Group several changes into one step with `BeginGroup` and
`EndGroup`, merge the steps of a repeated change with a `merge_id`, and bound
the history with `SetLimit`. The stack is the [undo library](../../org.solibre.undo/docs/README.md)'s
`undo::UndoStack`, which the toolkit ends the turns of and shows in the Edit
menu. A document's stack is `Document::UndoStack()`: the document is edited
exactly while the stack is not at its clean mark. A window lets go of its stack
when it closes; to run something then, add a handler with
`Window::OnClosed(handler)`, which runs once whether the window closes by
`Close`, its close button or its destruction, and leaves the handlers added
before it in place.

## Choose the kind of a window

```cpp
// A window with the close button only, which can't be resized.
WindowOptions options;
options.resizable = false;
options.minimum = {320, 160};
auto options_window = application.CreateWindow("Options", {320, 160}, options);

// A panel window: above its owner's app, hidden while the app is behind.
auto inspector = application.CreatePanelWindow(std::ref(window), "Inspector",
                                               {240, 200});
inspector->get().OnClose([&] { inspector_open = false; return true; });
```

An ordinary window takes `WindowOptions`: its title-bar buttons, whether it
resizes, and its least size. A panel window floats above all of its app's
windows while the app is the focused app, hides while the app is in the
background, closes with its owner, and closes on Escape or its close button
(through `OnClose`, if one is set). A dialog is neither: it is an ordinary
window kept above its owner. Ask a window already open for `Raise()` rather
than making a second.

## Run an app

```cpp
int main() {
  Application application;
  return RunApplication(application, "notes",
                        [&] { return controller.Start().has_value(); },
                        SayOnStandardError);
}
```

`RunApplication` connects, calls the function that makes the first windows,
and runs the loop, saying `notes: cannot connect to the display`,
`notes: cannot make the window` or `notes: <cause>` on a failure. A document
app's windows are made through the app framework (see "Make a document app").

## Give a widget a tooltip

```cpp
auto button = std::make_unique<Button>("Save");
if (!button->SetTooltip("Save the document")) { /* an empty or too long text */ }
```

Any widget takes one: 1 to 255 bytes of display text. The scene worker shows it
inside the window once the pointer has rested on the widget for 500 ms, placed
to stay within the window's edges, and it shows while your app is busy.
`SetTooltip(std::nullopt)` removes it. The text is also the widget's accessible
description, so say what the widget does, not what it looks like.

## Build a window with a stack sidebar

```cpp
auto window = application.CreateWindow("Pages", {900, 600}, {.minimum = {600, 400}});
auto split = window->get().SetContent(std::make_unique<SplitView>());
auto stack = split->get().SetContent(std::make_unique<PageStack>());
stack->get().AddPage(std::make_unique<Label>("First page"));
stack->get().AddPage(std::make_unique<Label>("Second page"));

auto sidebar = StackSidebar::Attach(application, split->get(), stack->get());
sidebar->get().SetPage(0, {"First", RowIcon::Stock(StockIcon::kDocument), "Pages", {}, {}});
sidebar->get().SetPage(1, {"Second", RowIcon::Stock(StockIcon::kFolder), std::nullopt, {}, {}});
sidebar->get().SetMode(SidebarMode::Auto(520, 720));
```

`Attach` puts the stack sidebar in the split view's sidebar pane; a row chosen
there shows its page, and a page shown by the app selects its row. In `Auto`
mode it shows the full list above the wide width, the strip of icons between
the two, and a menu button below the narrow one; at a medium width the menu
button opens the list as an overlay over the page. `SetSearch(true)` adds a
search field, and `AddFooterAction` a row that calls a handler instead of
showing a page. While a stack sidebar is attached, its mode alone collapses
the pane: `SplitView::SetCollapsed` gives `kNotPermitted`, as does
`SetContent`, which would replace the page stack the sidebar watches.

## Make a window with a plain sidebar list

```cpp
auto list = std::make_unique<SidebarList<std::size_t>>(application);
std::vector<SidebarEntry<std::size_t>> rows;
rows.emplace_back(SidebarRow<std::size_t>{"Home", RowIcon::Stock(StockIcon::kFolder), 0, {}, {}});
list->SetRows(std::move(rows));
list->OnSelected([](std::size_t place) { /* show it */ });
```

The list is one Tab stop and takes the arrow keys, Home and End while it has
focus, so you write no key code. Keep each row's value, not its position:
after `SetRows` the row of the value that was selected stays selected, so
select the row you want yourself when a row is added or removed above it.

## Make a document app

The document layer is not the toolkit's: it is the app framework's, in
`solibre::appframework`. Its [how-to](../../org.solibre.app-framework/docs/how-to.md)
and [tutorial](../../org.solibre.app-framework/docs/tutorial.md) show how to
make a document app, its Save and Open windows included (ADR 0034).
