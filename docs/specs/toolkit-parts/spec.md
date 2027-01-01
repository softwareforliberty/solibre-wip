# Spec: toolkit-parts

## Summary

The toolkit gains the parts Files and every later app need, and the apps
that carry their own copies move onto them: modifier keys on keys and
clicks; built-in list keys and type-ahead; window options, panel windows and
dialogs that stay above their owner; watching a descriptor; a breadcrumb
bar, status bar, toolbar, search field and tab view; a pop-up menu, a separator, an
app icon, an icon tile and a link, with a pointing-hand cursor; the app's
own About window; shared helpers; a
rule that a value that may be absent is an optional, with dialogs that
answer with the app's own values; an undo stack that text editing joins;
memory that reports running out; and an owned descriptor. Files, the
desktop, Text Editor (now on the document layer), Spreadsheet and the demo
move onto them. Users see Empty Trash as a prompt dialog, a clear button in
Files' filter, dialogs that no longer fall behind their window, each app's
About window belonging to the app, Edit > Undo and Redo in Text Editor, and
the demo showing every new part. App authors are the toolkit's users.

## Scope

**In scope:**

- The toolkit (`src/libraries/org.solibre.toolkit/`), the display's core and
  worker as the window kinds, modifiers, pop-up menus, About and undo need,
  and the `app` and `worker` interfaces.
- Files, the desktop, Text Editor, Spreadsheet, System Settings and the demo,
  as each section says; `service-kit` and `udev` for R59.
- gui.md, `GLOSSARY.md`, the earlier specs this task changes (R2), the
  decision records of R67, each bundle's `docs/`, the tests, the reference
  cases and the smoke test.

**Out of scope:**

- Steps 2 to 4 of the shared-file-parts plan: config `Binding<T>`,
  `Fd`/`Dispatch`, deleting Files' `ConfigDriver`; the file-operations and
  file-chooser libraries; ready-made Save and Open windows; a toolbar or
  status bar in Text Editor or Spreadsheet (both now have one, toolkit-polish
  R35, R36); a format-neutral document layer.
- Hand-written `EINTR` retries (a gate-work task).
- Minimize and zoom behavior; a panel window in any app but the demo; a
  context menu in any app; moving Files' `browse/` sources; keyboard
  navigation of menus (gui.md's Deferred).
- The About window's separate credit sections (designers, artists,
  translators), release notes, debug info, legal sections and other apps.
- A URL opener: a link opens nothing unless the app handles it (R72); links inside a
  label's text (rich-text spans), until a widget needs them.
- Text Editor's and Spreadsheet's Save and Open windows beyond R5, R9, R23,
  R41 and R61.
- Renaming the toolkit's existing `Colour` calls; new calls say `color`.
- Image Editor.

  Now: file-libraries R8, R9, R5: Files' `browse/` folder is gone. Its code is
  the file-operations and file-chooser libraries
  (`src/libraries/org.solibre.file-operations/` and
  `src/libraries/org.solibre.file-chooser/`), which Files, Text Editor and
  Spreadsheet name through entry-point headers only; read each `browse/` below
  as that library.

## Definitions

Glossary terms are as `GLOSSARY.md` says, with this task's additions: Panel
window, Title-bar buttons, Breadcrumb bar, Status bar, Toolbar, Search
field, Tab view, Pop-up menu, Separator, App icon, Icon tile, Link, About window, Undo
stack, Undo step, Typing step, Memory port.

- **Unchanged look:** a window's native reference cases and smoke
  references match those of the base commit, e7cde6f9, within the
  comparers' existing tolerances, without being retaken.
- **Owner:** what a dialog or panel window belongs to: a normal window of
  the same app, or the app itself.
- **Answer:** what a prompt dialog, a pop-up menu or a file chooser gives
  the app once, when it closes: the app's value for what the user chose,
  or **none** (an empty `std::optional`).
- **Nothing chosen:** Escape, the close button, Super+W, a button of the
  cancel role, the owner closing, or for a pop-up menu a press outside it
  or keyboard focus moving: each answers none.
- **Held modifiers:** of Super, Shift, Alt and Ctrl, those the window's
  worker has seen pressed and not released since the window last gained
  keyboard focus, either key of a pair counting; AltGr isn't Alt.
- **Active stack:** of an app, the undo stack of its window that last had
  keyboard focus among those with one, else the app's own stack, else
  none, as `QUndoGroup` forwards to one active stack (source:
  research/undo-managers.md).
- **Now line:** a line `Now: toolkit-parts R<n>: <the change>` under an
  earlier spec's requirement or section, with a change log row there.

## Requirements

### Before the work

- **R1:** The task's first commit after its spec and design changes only
  gui.md and the tests that quote its lines: Task sequence gains row 11
  `toolkit-parts` (large: the toolkit's window kinds, stock widgets, pop-up
  menu, About window, undo stack and shared helpers, with Files, the
  desktop, Text Editor and Spreadsheet onto them) and `terminal` becomes row
  12; the Layers table's toolkit row names the window kinds, the stock
  widgets, the pop-up menu, the About window and the undo stack, and cites
  ADR 0021 where it says ADR 0020; Service-side behaviors' text-editing
  bullet says undo still runs in the worker, but in a field or text area
  that joins an undo stack the app's stack orders it and it waits for the
  app (R51, R52), while a field kept out undoes without the app as before;
  Desktop says the app menu's About opens the app's own About window;
  Deferred's text-editing line says Text Editor's Edit menu holds Undo and
  Redo, the clipboard items staying deferred.
- **R2:** Each earlier spec requirement or section this task changes gains a
  Now line: files-app R10, R14, R16, R17, R26, R28, R30, R41, Empty Trash
  window, Properties window and Window; desktop R24, R25, R28, R33, R35,
  R37, R39, R45, R73, Manifest, App interface, Menu bar, Menus, Dock, About
  windows, Toolkit API, Limits, Edition layout, Reference cases and Smoke
  test; scene-workers R39 and Window record;
  text-editor R8, R11, R12, R19 to R28, R44, File menu, Alerts, Save and
  Open windows, Toolkit API and Limits; spreadsheet R23, R27, R49, R51 to
  R53, Menus, Toolkit API and Assumptions (no toolkit undo stack; Undo
  restores inputs, not values);
  toolkit-demo R49, R50, R58, Worker interface (`cursor` `shape`),
  Accessibility roles, Cursors, Demo window, Reference cases and Smoke
  test; display-core R16 and The scene (cursor shapes); and each other the
  design finds.

### Modifier keys

- **R3:** `Key` gains `modifiers`, the held modifiers as the press or
  release is sent, and the `app` interface's `key` carries them.
- **R4:** A click carries its count (desktop R73) and the held modifiers as
  the click is made: `Button::OnClicked(handler(Click))`, `Click` holding
  `count` and `modifiers`, replaces the count form; the plain form stays,
  and the handler given last, of either form, runs.
- **R5:** Files acts on R41's keys from `Key::modifiers`, and Text Editor's
  Open window from the same; `ModifierKeys` and every copy of modifier
  tracking in an app go. files-app R16 and R41 behave as before.

### List keys and type-ahead

- **R6:** `List` gains a selected row, or none: the app sets it
  (`SetSelected`) and reads it (`Selected`), and `OnSelected(handler(row))`
  is called for each selection the list's keys (R7, R8) make. The app draws
  the selection, as today. `SetSelected` of a row the list doesn't have
  gives `kOutOfRange`, the selection staying.
- **R7:** While its keys are on (`SetKeysEnabled(true)`; off by default), a
  list acts on each press its window gives the app (`Window::OnKey`'s keys)
  with no Super, Alt or Ctrl held: Home and End select the first and last
  row; Page Up and Page Down move the selection by a page, which the
  Assumptions below define, at least 1 row, stopping at the ends, Page
  Down with none selected taking the first row and Page Up the last. Each
  such selection scrolls to its row as `ScrollTo` does. With no rows the
  keys do nothing. A press the list takes reaches no `OnKey` handler. At
  most one list of a window has its keys on: turning on a second's gives
  `kOutOfRange`.
- **R8:** `List::SetTypeAhead(text_of_row)` turns type-ahead on: while the
  list's keys are on, a press with non-empty text that isn't a control
  character's and no Super, Alt or Ctrl held adds its text to the list's
  search, which starts empty again 1 second after the last such press, and
  selects the first row, in row order, whose text starts with the search,
  ASCII letters compared without case; with none, the selection stays.
- **R9:** Files' list and Text Editor's Open window use R6 to R8, Files'
  `browse/core/list_keys` and Text Editor's `kContentHeight` going;
  files-app R16, R17 and R31 behave as before, Page Up and Page Down now
  paging by the rows the list shows.

### Window kinds

- **R10:** `Application::CreateWindow` takes window options: the title-bar
  buttons (any of close, minimize and zoom; close alone by default) and
  whether the window resizes (it does by default). A window without the close button draws none,
  and Super+W does nothing to it. Minimize and zoom are taken and draw
  nothing until the OS supports them.
- **R11:** A **panel window** (`PanelWindow`, made with its owner and the
  options of R10) is shown above every normal window, its app's and
  others', while its app is the focused app, and isn't shown while it
  isn't, coming back at the same place and size when it is again. It takes
  keyboard focus as any window does; Escape while it has keyboard focus,
  and its close button, close it; it closes when its owner closes.
- **R12:** A dialog owned by a window is kept directly above that window:
  each raise of the owner, a press on it included, raises its dialogs with
  it, the newest topmost, and raising a dialog raises its owner just below
  it. The owner still takes presses, keys and focus as before. A dialog
  owned by the app stacks as an ordinary window.
- **R13:** Windows stack, bottom to top: normal windows, each with its
  dialogs (R12); the focused app's panel windows, the last raised topmost,
  a press raising one as any window's raise does; the
  desktop's `bar` and `dock`; then menus, the desktop's and pop-up menus
  (R25). Desktop R35 holds within this.
- **R71:** The core's window record (scene-workers' Window record) lists a
  dialog as any window, directly above its owner; a panel window while it
  is shown, and not while it is hidden; and no line for an open pop-up
  menu, `focused` being `0` on every line while one is open, as while a
  `menu` window is shown.
- **R14:** The `app` interface becomes version 8 and `worker` version 7,
  each keeping version 7's and 6's messages with [App
  interface](#app-interface)'s changes. An owner or anchor that isn't the
  sender's own normal window or one of its nodes, and a panel window or
  pop-up menu message from the desktop's connection, is a protocol error
  as the worker's other window rules are; the toolkit gives `kOutOfRange`
  for each before sending. An open pop-up menu message while the app's
  pop-up menu is open closes that one first, answering none (R25).

  Now: toolkit-showcase Q2: the `app` interface becomes version 9 and
  `worker` version 8, each keeping version 8's and 7's messages.
  Now: toolkit-showcase R9: a `SplitView` with a divider the worker drags;
  its messages are `set-divider`, `divided` and `box-sized`.
  Now: controls-state-in-app-part-1 R1, R14: the toolkit sets the width from
  the divider's `box-pointer` events, and `divided` is gone.

### Files onto the dialogs and window kinds

- **R15:** Empty Trash… shows a prompt dialog owned by the target window,
  titled `Files`, with files-app's text and the buttons `Cancel` (cancel
  role) and `Empty Trash` (destructive role), in the dialogs' look; Enter
  does nothing. `Empty Trash` empties the Trash as files-app R10 says, as
  it is when pressed; nothing chosen does nothing. Files' other windows
  keep working while it is shown, and Empty Trash… then raises it.
  Files' `SmallWindow` goes.
- **R16:** Properties is an ordinary window with the close button only, not
  resizable, stacking as any window; it is otherwise as files-app R28 and
  its Properties window say, with an unchanged look.

### Watching a descriptor

- **R17:** `Application::Watch(descriptor, on_readable)` calls `on_readable`
  on the thread of `Run`, once in each event-loop turn in which the
  descriptor (an owned descriptor, R59) is readable, at end of file, hung
  up or in error, until the watch it gives is destroyed, which may be done
  inside the handler. It adds no timer: an idle app wakes only when a
  watched descriptor becomes ready. A descriptor that isn't open or is
  already watched gives `kOutOfRange`, a 65th watch `kLimit`, and before `Connect`
  `kNotConnected`; nothing is watched then.
  Now: config R9: the descriptor may also be given as a plain `int` that
  something else owns, which stays open until the watch is destroyed (ADR
  0028); the refusals are the same.

### Body label

- **R18:** `Label::Body(text, color)` gives a label of `text` in `font.body`
  and the color role or token `color`; Files' `BodyLabel` goes.

### Stock widgets

Each is generic, naming nothing of files, and draws as [Stock
widgets](#stock-widgets) says.

- **R19:** `BreadcrumbBar` shows a row of segments, each a button of its
  text, with `›` between them; with more segments than its most shown (4
  by default), the first, a `…` label, then the last most-shown-less-one,
  eliding by count as files-app R14 does, never by width.
  A click on any segment but the last calls `OnSegment(handler(index))`
  with its index among all segments. With no segments it shows nothing.
  `SetMostShown` outside 2 to 64, and `SetSegments` with a text outside 1
  to 255 bytes of display text, give `kOutOfRange`, changing nothing.
- **R20:** `StatusBar` shows its text along the window's bottom edge;
  `ShowMessage(text)` shows `text` in its place until `ClearMessage()`, a
  later `ShowMessage`, or the duration given with it ends; the text set
  meanwhile is shown once the message goes. A duration outside 0.1 to
  3,600 seconds gives `kOutOfRange`, showing nothing new.
  Now: toolkit-polish R26 to R33, R42, R45: a `StatusBar` has one of two
  styles, chosen when it is made. The full-width style, small (22 units) by
  default or large (32), is a row the app fills with widgets as it fills a
  `Toolbar`; a message hides its widgets and shows in their place, and
  `SetText` on it gives `kOutOfRange`. The short style is `StatusBarStyle::Short()`:
  one text over the bottom leading corner of the widget it is placed in, as
  here but taking no room, at most half that widget's width, and hidden while
  it has no text and no message; `Add`, `Insert` and `SetEdgeLine` on it give
  `kOutOfRange`. Either style has a shown setting, on by default.
- **R21:** `Toolbar` is a row of buttons and controls along a window's top,
  the app adding them in order, one of them able to grow to the rest.
- **R22:** `SearchField` is a text field with a clear button shown while it
  holds text; a click on the clear button, and Escape while the field has
  focus, empty it, each telling `OnEdited` as an edit does, and Escape
  also calls `OnEscape`; `OnEdited` is told only when the text changes, so
  Escape in an empty field calls only `OnEscape`. The clear button takes no
  focus and isn't in the Tab order. Its placeholder is `Search` unless set.
- **R70:** `TabView` shows a strip of 1 to 16 tabs, each titled 1 to 32
  bytes of display text (else `kOutOfRange`), over the content of the one
  selected tab, the first unless set, as NSTabView, QTabWidget, SerenityOS's
  `TabWidget` and WinUI's `TabView` do; with no tab it shows an empty strip
  and `Selected` gives none. A click on a tab, or Space or
  Enter while it has focus, selects it and calls `OnSelected(handler(index))`;
  `SetSelected` selects one from code without calling it, and of a tab it
  doesn't have gives `kOutOfRange`, the selection staying. The switch is the
  app's, so in a busy app it waits as a button's click does. Each tab is
  focusable as a button is; the nodes of tabs not selected are drawn
  nowhere, take no focus and are skipped by Tab, and a focused control in a
  tab that stops being selected loses the focus.
- **R23:** Files' window builds its toolbar, path bar, filter field and
  status bar from R19 to R22: the path bar a breadcrumb bar of folders
  (files-app R14), the status message a `ShowMessage` (files-app R5, R26).
  Its window has an unchanged look but for the filter's clear button while
  it holds text; Text Editor's and Spreadsheet's Save and Open windows show
  the same breadcrumb bar, with an unchanged look.

### Pop-up menu

- **R24:** `PopUpMenu` holds 1 to 32 items (Now: file-tracking R42: 1 or
  more, bound only by memory), each a title, an optional
  shortcut text drawn at its end, whether it is enabled, and the app's
  value, or a separator. `Show` opens it below a widget of a shown window,
  its left at the widget's left, or with its top-left at a point in a
  window's content, moved left and up to stay on screen, sized and drawn as
  desktop's [Menus](../desktop/spec.md#menus) says, but never wider than
  480 units: an item's title, then its shortcut text, is cut to fit,
  ending in an ellipsis. A pop-up menu taller than the screen opens with
  its top at the screen's top, the items past the screen's bottom edge not
  shown. It may cover the desktop's bar and dock.
  Now: toolkit-showcase R17, R25: an item may be checked, and `Show` may
  open the menu beside a widget (`beside`), 4 units after that widget's
  trailing edge with its top at the anchor's, kept on screen as a point's
  place is; the anchor's place is where its widget is shown, a scroll's
  offset applied.

- **R25:** An open pop-up menu takes keyboard focus. A click on an enabled
  item closes it and answers that item's value; a click on a disabled item
  or a separator does nothing. Escape, a press outside it (which goes
  nowhere else), keyboard focus moving, its window closing, and the app
  opening another pop-up menu close it, answering none. Its hover and
  closing work while the app hangs; the answer waits for the app.
- **R26:** A pop-up menu belongs to the window it is shown in, the
  widget's or the point's, and one shown while that window hasn't keyboard
  focus closes at once, answering none. A title outside 1 to 64 bytes of
  display text, a shortcut text over 16 bytes, no items or more than 32
  (Now: file-tracking R42: no items only), a
  widget in no shown window or in a hidden box (R70), a window that is
  closing in this turn, and a point outside its window's content give
  `kOutOfRange`, showing nothing. A shortcut text binds no key.
- **R27:** The desktop's menus are pop-up menus anchored to the bar's
  titles, shown as its `menu` desktop windows (desktop R35, at most 2 as
  its Limits say), not through the app's pop-up menu message. R25's
  closing on keyboard focus moving and R26's focus rule don't apply to
  them: they open and close as desktop R24 to R30 say, their look
  unchanged but for R24's cap: at most 480 units wide, a longer title,
  then shortcut text, cut to fit and ending in an ellipsis, which
  desktop's Menus' Now line states.

### Separator

- **R28:** `Separator` is a 1-unit line, horizontal or vertical, in the
  color role `separator` unless set, with an inset at each end. The menu
  bar's bottom line uses it, with an unchanged look, and the toolbar and
  status bar take one at their window edge when the app asks. A pop-up
  menu's separators, which the worker draws from the menu's items, look as
  a `Separator` in the menu's color and insets would, unchanged from
  desktop's Menus.

### App icon and icon tile

- **R29:** `AppIcon(application, bundle, icon, size)` is an image of the
  icon `icon` of the bundle folder `bundle`, or, when `icon` is empty or
  either raster can't be read, of the toolkit's generic app icon, which is
  the desktop's `icons/app.svg` moved unchanged into the toolkit's bundle.
  A size outside 16 to 256 units gives `kOutOfRange` from `SetSize`, and
  the constructor, which cannot fail, draws it 48 units across then. An
  icon's files are 48 units across (desktop Icon files) and are drawn
  scaled to the size, nearest neighbor, the raster the scale needs; the
  generic icon's folder is the toolkit's bundle folder
  (`libraries/org.solibre.toolkit/0`). The dock and the About window use
  it.
- **R30:** `IconTile` is a square button holding an app icon, with an app's
  name as its accessible label and a fill role the app sets for its state,
  `dock.tile` until it does; the dock's tiles are icon tiles with an
  unchanged look, their sizes, colors and states the dock's: the icon's
  side and 8 units, 12 round, padding 4.

### Link

- **R72:** `Link` is a button drawn as a link, as GTK's `GtkLinkButton` and
  WinUI's `HyperlinkButton` are (source: research/link-widgets.md): it
  takes focus, Tab, activation by a click, Enter and Space, and the
  enabled state as a `Button` does, has the accessibility role `link`, which
  the display's roles gain, and draws as [Stock widgets](#stock-widgets)
  says, always underlined as in macOS, GTK and WinUI. Its text is 1 to 255
  bytes of display text and its optional URL as the manifest's `website`
  (else `kOutOfRange`, changing nothing). Activating it calls
  `OnClicked`; with no handler it does nothing, as SerenityOS's `LinkLabel`,
  since Solibre has no web browser; a later URL opener becomes the
  default.
- **R73:** A link's visited state is off unless the app turns it on for
  that link (`SetTracksVisited(true)`), as GTK's `visited`; then, once
  activated, it is drawn in `link.visited` until the app clears it
  (`SetVisited(false)`). `SetVisited` sets the state whether or not the
  link tracks it; tracking only makes activation set it.
- **R74:** The worker's cursor shapes gain `pointer`, beside `arrow` and
  `text`, and the core draws it as a pointing hand as [Cursors](#cursors)
  says; the worker asks for it while the pointer is over an enabled link.
- **R75:** The toolkit runs what every app, the desktop and the demo each
  did alike: `RunApplication(application, name, start, say, made)` connects (a
  connection made already runs as it is), calls `start`, which gives
  whether the app's first windows were made, and runs the loop. Each
  failure is one line to `say`: `<name>: cannot connect to the display`,
  `<name>: cannot make the <made>` (`made` is `window` unless the caller
  names what its first windows are, as the desktop's `menu bar`), or, when `Run` gave a status other than
  0 for a cause, `<name>: <cause>`. The status is what `Run` gave, and 1
  for each failure above. `ShowDocumentWindow(application, title, size,
  minimum, build)` makes a document's window and its content as `build`
  gives it, closing the window when `build` fails, and gives the error
  `build` gave. Text Editor, Spreadsheet, the demo, Files, System Settings and
  the desktop run through `RunApplication`, and the document apps and the
  demo show their windows through `ShowDocumentWindow`.

### About window

- **R31:** A manifest may give the About values of [Manifest](#manifest),
  each mapped from what AppKit reads from Info.plist or libadwaita from
  AppStream (source: research/about-windows.md); each other rule of
  desktop's Manifest holds.
- **R32:** Picking an app's `About <name>` sends the app `about`, which a
  busy or hung app keeps one of, as `settings` (desktop R28), so About
  acts once the app does. The toolkit answers `about` by showing its About
  window in the app's own process, as AppKit, libadwaita, SerenityOS and Qt
  do (source: research/about-windows.md), unless the app set
  `Application::OnAbout(handler)`, which runs instead. While the app is
  gone (desktop R28), its `About <name>` item is disabled, a gone app
  having no process to show it.
- **R33:** The **About window** is the app's ordinary window, titled `About
  <name>`, with the close button only, not resizable, holding [About
  window](#about-window-1)'s content from the app's manifest, each value
  replaced by the one the app set in `AboutOptions`; a value neither gives
  is left out, with its line. Its website, support and issue links are
  links (R72) with no handler, so they open nothing yet. At most one is
  open per
  app: asking again raises and focuses it. It closes when the app quits and
  counts toward the app's 256 windows, but for no rule of the app's own:
  it is never a target window, and an item enabled "while the app has a
  window", such as files-app R10's, R12's and R32's, stays disabled while
  it is the app's only window. `Application::ShowAbout()` shows it from
  code. `SetAboutOptions` gives `kOutOfRange` for a value outside its
  manifest range (R31). A link's line longer than 40 characters has its
  URL under its text, centered, and the window's height is estimated from
  the lines' lengths, the worker laying the text out.
- **R34:** The desktop keeps only About Solibre, as desktop R24 and R39 say
  of it; its app About window and `core/about_content` for apps go.
- **R35:** The manifests of Files, Text Editor, Spreadsheet, System
  Settings and the demo each give `license="GPL-3.0"`, from the
  repository's `LICENSE`, and these placeholders, which point at no real
  site (RFC 2606's reserved `.example`) until the project has its own:
  `developer="The Solibre project"`, `credits="The Solibre project"`,
  `website="https://solibre.example/"`,
  `support="https://solibre.example/support"` and
  `issues="https://solibre.example/issues"`. They give no `version`,
  `build`, `summary` or `copyright` until releases have them.

### Helpers

- **R36:** The toolkit gives `Ignore(result)` (an `expected` of any value or
  a `bool`, discarded on purpose), a typed add that gives a child back as
  its own type, `All({steps})` (the first error of several steps that each
  give `std::expected<void, Error>`, or success), `FirstError(results...)`,
  `Units(n)` (`Metric::Units(n)`), `Label` with a font and color in one
  call, and the card layout: a window's content as a column padded
  `card.padding` with gap `card.gap` and fill `card.fill`, ending in a row
  of buttons aligned `end`, which the dialogs and the About window use.
  Every copy goes: `ignore.h` of System Settings, Spreadsheet and Text
  Editor, Files' and the desktop's `Ignore`, `Units` and `MakeLabel`, the
  demo's `AddTo` and `FirstError`, and Text Editor's `window_parts.h`.

### Optionals, not nulls

- **R37:** In the toolkit's public API, a value that may be absent is a
  `std::optional` (a reference one `std::optional<std::reference_wrapper<T>>`),
  never a null pointer, a sentinel or a `bool` with an out value;
  `std::expected` stays where an error says why. Every call this task adds
  keeps it, and every call on master that breaks it changes, as the design
  lists them, among them the dialogs' `owner`, `Container`'s `before`, and
  `DocumentController::Start`, which gives `std::expected<void, Error>`.
- **R38:** A dialog's buttons each have a role: plain, cancel, default or
  destructive, at most one cancel and one default, else `kOutOfRange`.
  Escape, the close button and Super+W press the cancel button, or with none
  answer none; Enter presses the default one, or with none does nothing.
  A destructive button is drawn in `button.destructive.*`, the others as
  today's buttons. Qt, WinUI and GTK give Escape and Enter these meanings,
  and SwiftUI and libadwaita have the cancel and destructive roles (source:
  research/dialog-results.md); the keys for SwiftUI's and libadwaita's
  roles, which they don't document, are Solibre's own.
  Now: basic-widgets R37, R38: except the progress dialog: its cancel button,
  and Escape when it has one, ask the app to cancel and leave it open; only a
  closeable one has a close button and is closed by Super+W, or by Escape when
  it has no cancel button.
- **R39:** `PromptDialog` buttons each carry a value of the app's own type,
  but a cancel-role button, which carries none;
  the answer is `std::optional` of it, nothing chosen answering none, as
  Flutter's `showDialog<T>` and SerenityOS's `FilePicker` answer (source:
  research/dialog-results.md), so reordering buttons changes nothing the
  app reads. `Show` still gives
  `std::expected` for a dialog that couldn't be shown, which never
  answers. The app's own `Close` closes it calling no handler.
  A dialog's `Handle()` gives a `DialogHandle` holding it weakly: its
  `Raise`, `Close` and `IsOpen` do nothing, and say so, once the dialog is
  answered, closed or gone, so an app never uses a dead dialog.
- **R40:** `MessageDialog`'s one button is both its cancel and default
  button; `OnDismissed` is called for every close but the app's `Close`, the
  owner closing included.
- **R41:** A `FileChooser` answers once, after its window has gone: for an
  Open window the path, for a Save window the folder and name, or none for
  nothing chosen or the layer's `Close`; `ChooserAnswers`' `Escaped` and
  `Closed` fold into that empty answer. The document layer, Spreadsheet's
  and Text Editor's choosers follow, behaving as before.
  Now: app-framework R8, R10, R30: the port (`FileChooser`, `FileChoosers`,
  `ChooserAnswers`) is the app framework's, in `solibre::appframework`; the
  file-chooser library's `FolderChooser` answers its own types
  (`filechooser::ChooserAnswers`), which the app framework adapts; the
  answer rule holds as written.
- **R42:** Spreadsheet's, Text Editor's and Files' dialogs use R38 to R41:
  Save changes `Don't Save` (plain), `Cancel` (cancel), `Save` (default);
  Replace `Cancel` (cancel), `Replace` (default); message dialogs `OK`;
  each with an unchanged look.

### Undo stack

- **R43:** An `UndoStack` takes **undo steps**: the app registers how to
  reverse a change, a closure, with the step's name. Undo runs the
  top step's closures, newest first, and what they register meanwhile
  becomes the redo step of the same name; Redo runs that, and what it
  registers becomes the undo step again. A registration outside Undo and
  Redo drops every redo step. This is NSUndoManager's rule (source:
  research/undo-managers.md).
  Now: app-framework R2 to R6: R43 to R52 describe the undo stack, which
  now lives in the public undo library (`solibre::undo::UndoStack`,
  `<solibre/undo/undo_stack.h>`), with no application; it ends its own
  turns when the owner calls `EndTurn`, which the toolkit does at the end
  of each event-loop turn for every stack it uses, and its errors are
  `undo::Error`. The toolkit keeps the ready-made items
  (`toolkit::AddUndoItems`) and the fields' Typing steps (R51), which
  stand on the stack through `undo::StandIns`.
- **R44:** Registrations of one event-loop turn make one step by default,
  as NSUndoManager groups by run-loop pass (source:
  research/undo-managers.md); explicit groups, which nest, make one step of
  what they hold; a turn or group that registers nothing adds no step. A
  Typing step (R51) is always a step of its own, never grouped with the
  turn's other registrations, so a busy app catching up makes the same
  steps as an idle one; one that comes while an explicit group is open
  goes on the stack above that group's step when the group closes, and
  pausing doesn't apply to it.
  Registration can be paused, pauses nesting, each `Resume` ending one
  `Pause`, and nothing registered while paused is kept. Groups still open
  at the end of a turn are closed then, as `EndGroup` would. A `Resume`
  without a `Pause`, an `EndGroup` without a group, `Undo`, `Redo` or
  `SetClean` while a group is open, and `Undo`, `Redo`, `SetClean`,
  `BeginGroup` or `EndGroup` while the stack's Undo or Redo runs give
  `kOutOfRange`, changing nothing: Solibre's own rule, where NSUndoManager
  raises and QUndoStack does nothing (source: research/undo-managers.md).
  Now: file-tracking R40: typing steps are the toolkit's, each a step of its
  own, merged by the keys' event times.
- **R45:** A stack has no limit of steps unless the app sets one of 1 to
  1,000 (`kOutOfRange` outside), as NSUndoManager and QUndoStack have none
  by default (source: research/undo-managers.md); a stack over its limit
  drops the oldest steps.
- **R46:** A step registered with a merge id equal to that of the top undo
  step merges into it, keeping that step's earliest reversal, unless the
  top step is at the clean mark, so a save always separates two merged
  runs, as in QUndoStack and SerenityOS's `UndoStack` (source:
  research/undo-managers.md), or has been undone and redone, which is
  Solibre's own rule.
- **R47:** Now: file-tracking R40: the steps are the toolkit's, in the app, and a field or area kept out of every stack has a stack of its own of up to 100 steps. `RemoveAll()` destroys every step, undo and redo, running none, as
  NSUndoManager's `removeAllActions` does, for an app that replaces what
  its steps change (R54), losing the clean mark, and giving `kOutOfRange`
  with a group open or a reversal running. `SetClean()` marks the stack's place, as a save does; the stack
  is clean while at that place, and never again until the next `SetClean`
  once the step at it is dropped (R43, R45), a step between the stack's
  place and the mark is dropped without being run (R51), any step is
  dropped by R48, whether before or after other reversals of it ran, or a
  Typing step isn't held (R51), so the stack is never clean over a change
  it didn't undo. `OnChanged(handler)` is
  called once at the end of each turn in which can-undo, can-redo, either
  title or clean changed.
- **R48:** When a reversal reports it changed nothing, that Undo or Redo
  runs no more of the step, which is dropped; what the reversals that ran
  before it registered becomes the redo (or undo) step as R43 says, and
  with none run before it nothing does.
- **R49:** Now: file-tracking R40: typing runs of one second or less are one step, by the keys' event times. Registering a step the app makes either gives `kNoMemory` before
  the app changes anything, leaving the stack as it was, or holds the
  step, which then joins the stack without failing: its memory comes
  through a memory port (R58). While Undo or Redo runs, each reversal may
  register one reversal no larger in memory than itself (its closure's
  stored size), for which the stack holds room before running any; a
  second, or a larger one, gives `kOutOfRange` and isn't kept, the step
  then having no such redo or undo, Solibre's own rule. An Undo or Redo
  that can't hold that room gives `kNoMemory` before running any reversal,
  changing nothing. A reversal takes no other memory: whatever its change
  needs it holds from when it is registered, such as Spreadsheet's
  prepared change (R54), so a reversal never fails for want of memory and
  Undo and Redo never need memory they didn't hold. Typing steps are as
  R51 says.
- **R50:** Now: file-tracking R40: the items undo the typing steps of the focused field or area as well. The toolkit's ready-made Undo and Redo items act on the active
  stack: `Undo <name>` and `Redo <name>`, `Undo` and `Redo` for a step with
  no name, as QUndoStack titles them (source: research/undo-managers.md),
  or `Undo` and `Redo` disabled with no step or no active stack, which is
  Solibre's own, QUndoGroup giving empty titles; shortcuts Super+Z and
  Super+Shift+Z. A step with no name is one whose name was never set; a
  name set is 1 to 59 bytes of display text, else `kOutOfRange`, an empty
  name included.
- **R51:** A field or text area of a window with a stack joins that stack,
  unless the app keeps it out: each of its undo steps (text-editor R8, R44)
  is a **Typing step** named `Typing`, whose undo and redo ask the worker
  to undo or redo that field's step. Super+Z and Super+Shift+Z on a
  focused field that joins a stack act as the active stack's Undo and Redo,
  so one undo order covers text and app changes. A text area's Typing
  steps stay on the stack; a text field's drop from it when keyboard focus
  leaves the field, as macOS says of its fields: "once the insertion point
  leaves the field or cell, prior operations cannot be undone" (source:
  research/undo-managers.md). The app setting the
  field's text, or removing it, drops its Typing steps; a Typing step the
  worker no longer holds changes nothing (R48). A step an app registers of
  its own, outside Undo and Redo, ends the typing run of every field that
  has Typing steps (the toolkit sends `text-break`), and the worker ends
  every joined field's typing run of an app before it sends that app any
  message but these: a field's or area's own edit and step reports, field
  focus, hover, resize, window focus, rows wanted, `undo-asked`, and a key
  that is a modifier key alone or a release or repeat of a key a field
  took. So a click, a switch's flip, a submission, a grid event, a menu
  pick, a pop-up menu's answer, a close, another field's edit and any
  other key each end the run, and text typed after it is a new Typing
  step above the step it leads the app to register. For a step no input
  caused, such as one a timer registers, text the worker takes before the
  app's `text-break` reaches it may still join the run under that step. A Typing
  step the stack cannot hold for want of memory is not on the stack; the
  field's older steps then answer `stale` and go (R48). A field kept out
  undoes as text-editor R8 and R44 say.
  Now: file-tracking R40: a field or area that joins no stack has a stack of
  its own, of up to 100 steps, held by the toolkit.
- **R52:** An Undo or Redo asked of a stack while its app is not responding
  or stopped acts, in order, when the app next handles it, as the core
  keeps `picked` (desktop R28), Super+Z and Super+Shift+Z in a field or
  text area that joins a stack included, so one undo order holds; text
  typed meanwhile goes on as before.
- **R53:** Each `Document` has a stack, which its window's fields and areas
  join: `Undo`, `Redo`, `CanUndo` and `CanRedo` default to it, and the
  document is edited exactly while it isn't clean; saving sets clean, as
  NSDocument's edited state follows its undo manager (source:
  research/undo-managers.md).
  Now: app-framework R8, R9: `Document` is the app framework's, in
  `solibre::appframework`, and its stack is an `undo::UndoStack` that the
  window shares (R6); the rule holds as written.
- **R54:** Spreadsheet's undo steps are on its documents' stacks, each of
  limit 100, keeping spreadsheet R23 and R49 (a step it can't register is a
  change it can't hold), its edit and formula fields kept out (R51);
  `SheetUndo` goes. Edited follows the clean mark (R53), replacing
  spreadsheet R27's comparison of inputs, so retyping a cell's saved input
  leaves the document edited. A commit's step is named `Typing` and a
  clear's `Clear`. Each step holds its change prepared: the cells, inputs
  and values the change displaced, kept when it is made, so its Undo and
  then its Redo each swap them back and take no memory (R49), and
  spreadsheet R49 holds for undo and redo with no step lost. The values
  swapped back are those the sheet showed before the change, which is
  what recalculating them gives.
- **R55:** Files' operations register on one app stack of limit 1, its fields
  kept out; files-app R12 and R13 behave as before.
  Now: app-framework R6: the stack is `application.UndoStack()`, the
  undo library's, and the operations register on it as before.
- **R56:** Text Editor's text area joins its document's stack, and the
  document layer gives it the Edit menu of Undo (Super+Z) and Redo
  (Super+Shift+Z) acting on it; undoing back to the last save clears
  ` — Edited`.
- **R57:** The demo's fields join its window's stack, `Count` registers a
  step `Count` that sets the count back, and its Edit menu holds the
  ready-made items. System Settings, having no field, is unchanged.
  Now: app-framework R6: the Edit menu's items are added with
  `toolkit::AddUndoItems`, and `Count` registers on the undo library's
  stack.

### Memory that reports running out

- **R58:** One public memory port, which says when it can't give memory,
  and small containers over it (a growing array, a text, a fixed array)
  that report the same, take the place of Spreadsheet's `SheetMemory`,
  `FallibleVector`, `FallibleText` and `FallibleArray` and the toolkit's
  `core/alloc_array.h`, which go. The toolkit's internals, Spreadsheet and
  the undo stack use them; spreadsheet R49 holds. They live in the toolkit,
  or in a new public library the toolkit links, which then gives its
  manifest's visibility (ADR 0016) and a Now line on toolkit-demo R3.

  Now: app-framework R31: they are the public header-only library
  `org.solibre.memory` (`src/libraries/org.solibre.memory/`), as
  `<solibre/memory/memory.h>` in `solibre::memory`, with no alias in the
  toolkit (ADR 0036, which amends 0026). The toolkit and Spreadsheet name it.

### Owned descriptor

- **R59:** A public owned descriptor closes its descriptor when destroyed,
  moves but doesn't copy, and can give its descriptor up. Files'
  `sys/descriptors.h` and Text Editor's `sys/descriptor.h` go;
  `service-kit`'s `unique_fd.h` and `udev`'s `sys/unique_fd.h` become the
  same one where their layering allows, else internal code under
  `src/internal/` (ADR 0015) holds it for all.

### Text Editor onto the document layer

- **R60:** Now: file-tracking R19 to R25: the controller also keeps Open Recent, and R44: the toolkit's editor holds the text. Text Editor is a `Document` subclass under `DocumentController`,
  as Spreadsheet is, its own reading and line endings
  (`core/document_text.h`) kept. Its `titles`, `save_name`, `document_files`,
  `file_calls`, `editor_state`'s save-changes flow, `alert_window`,
  `document_model`, `editor_menu` and `window_parts` go. It behaves as
  text-editor R19 to R28 say, but for R56; each other difference the design
  finds is recorded in a Now line, and asked of the user when it changes
  what Text Editor does.
  Now: app-framework R8, R16: `Document` and `DocumentController` are the
  app framework's, which Text Editor links in place of the file libraries.
- **R61:** Text Editor's `FileDialog` becomes its `FileChoosers` over Files'
  `browse/`, as Spreadsheet's are, on the list keys (R9) and modifiers
  (R5), behaving as text-editor's Save and Open windows say.
  Now: app-framework R10, R16: Text Editor's `FileChoosers` come from the app
  framework's `MakeFileChoosers(application, pins)`, which makes the
  file-chooser library's windows.

### The demo

- **R62:** The demo's one window shows every new part in a tab view
  ([Demo window](#demo-window)), its earlier content unchanged in the
  `Basics` tab and the new parts in the `Parts` tab: the toolbar, status
  bar, breadcrumb bar and search field, separators, a pop-up menu, an app
  icon, an icon tile and a link; and from it a panel window, a dialog above its
  owner, and a window with the title-bar options. A tab view rather than a
  scrolling page, since the `Basics` list already grows to the window's
  height, and a list in a scrolling page would scroll inside it. Every
  part stays usable at the window's minimum size. Its About window is the
  toolkit's.
  Now: toolkit-showcase R28 to R33: the window is a split view of a stack
  sidebar and eight pages, and the `Basics` and `Parts` tabs are gone.

### Tests, docs and build

- **R63:** Native tests cover R3 to R62 and R70 to R75 against the toolkit's fake worker,
  the worker's scene tests and the core's stacking tests, with fakes of the
  file system, clock and memory: every protocol error of R14, each answer
  of nothing chosen, failing allocations in turn for R49 and R58, and
  Typing steps kept in step with a fake worker's history.
- **R64:** The gate runs [Reference cases](#reference-cases); `make
  update-references` rewrites them.
- **R65:** Boot 2 runs [Smoke test](#smoke-test)'s rows; the references
  named there, each with its cause, are retaken, and every other is
  unchanged.
- **R66:** The toolkit's docs cover every new part for app authors, with a
  how-to for undo and one for the window kinds; the display's the new
  messages and stacking; Files', the desktop's, Text Editor's,
  Spreadsheet's and the demo's pages their changes; `docs/README.md` links
  this spec's folder and the new records. The `Doxyfile` covers the new
  public headers by toolkit-demo R76's rules.
- **R67:** The design records, each in a decision record: the optionals
  rule (R37); how the display keeps windows above their owner and hides
  panel windows (R11 to R13); the undo stack and Typing steps, superseding
  ADR 0022's "no undo stack yet"; and where the memory port and owned
  descriptor live (R58, R59), the memory port's record amending ADR 0020,
  whose rule holds with the shared port and containers, and ADR 0020
  marked to say so.
- **R68:** gui.md's other sections hold: no Wayland or X11 path, no
  exceptions, no new library in the core or the helpers, and the worker's
  allow-list gains no call that opens a path.
- **R69:** `make run` ends showing the desktop with every behavior of R3 to
  R62 and R70 to R74 working under the host's mouse and keyboard.

## Interfaces

### App interface

Now: file-tracking R29, R42: `menu-items` and `menu-items-end` carry each menu and submenu list in batches of at most 32 beside `count`, and `open-pop-up` takes the same; the old `items` stay declared.

`app` version 8, `worker` version 7; the design names the messages.

| Change | Fields |
| --- | --- |
| `key` (worker) | gains `modifiers`: Super, Shift, Alt, Ctrl as bits |
| `region` `clicked` (worker) | gains `modifiers` |
| `create-window` (app) | gains `buttons` (close, minimize, zoom), `owner` (a window of the sender, or none) and kind `panel`; a dialog is a `normal` window with an `owner` |
| pop-up menu | app to worker: open at a node, or at a point of a window, with its items; worker to app: the picked item, or none, once. Now: file-tracking R42: `open-pop-up` has a `count`, and the items follow in `menu-items` batches |
| `about` (worker) | none (R32) |
| `cursor-shape` (`worker` protocol, worker to core) | gains `pointer` (2) (R74) |
| node `role` (app) | gains `link` (R72) |
| undo | app to worker: undo or redo a field's or area's step, and end a field's typing run; worker to app: each step added, merged, undone, redone, stale or cleared, by field and serial, so the stack keeps in step (R51) |

`worker` 7 carries modifiers, owners, panel windows, pop-up menus and `about`
between the core and the worker.

### Toolkit API

| Class | Calls |
| --- | --- |
| `Key`, `Click` | `modifiers`, a set of Super, Shift, Alt and Ctrl; `Click` also `count` |
| `Application` | `CreateWindow` with `WindowOptions`; `Watch`; `OnAbout`, `ShowAbout`, `SetAboutOptions`; `UndoStack()`, the app's own stack, made on first use (Now: app-framework R6: an `undo::UndoStack`) |
| `Window` | `UndoStack()`, made on first use; `SetUndoStack` to share a document's (Now: app-framework R6: they give and take the undo library's `undo::UndoStack`; `OnClosed` adds a close handler, R32) |
| `PanelWindow` | made by `Application` with an owner and `WindowOptions`; a `Window` otherwise |
| `List` | `SetSelected`, `Selected`, `OnSelected`, `SetKeysEnabled`, `SetTypeAhead` |
| `Label` | `Body(text, color)`, and the one-call font and color label |
| `BreadcrumbBar` | `SetSegments(texts)`, `SetMostShown(n)` (2 to 64), `OnSegment` |
| `StatusBar` | `SetText`, `ShowMessage(text, optional duration)`, `ClearMessage`, `SetEdgeLine(bool)` (Now: toolkit-polish R26 to R33, R42: a `StatusBarStyle` given to the constructor, `FullWidth(size)` by default or `Short()`; `Add`, `Insert`, `Remove` and `Clear` for a full-width bar; `SetShown` and `IsShown`) |
| `Toolbar` | `Add` as a `Row`'s, `SetEdgeLine(bool)` |
| `SearchField` | a `TextField`'s calls and `OnEscape` |
| `TabView` | `AddTab(title, content)`, `SetSelected`, `Selected`, `OnSelected` |
| `PopUpMenu` | `AddItem(title, shortcut, value)`, `AddSeparator`, `SetEnabled`, `Show(at widget or point)`, `OnAnswer(handler(optional value))` |
| `Separator` | `Separator(orientation)`, `SetColor`, `SetInsets` |
| `AppIcon`, `IconTile` | R29, R30 |
| `Link` | `Link(text, optional url)`, `SetText`, `SetUrl`, `Url`, `SetEnabled`, `OnClicked`, `SetTracksVisited(bool)`, `SetVisited(bool)`, `Visited` |
| `UndoStack` (Now: app-framework R2, R6: the undo library's `undo::UndoStack`, `<solibre/undo/undo_stack.h>`; `AddMenuItems(menu)` is `toolkit::AddUndoItems(application, menu)`) | `Register(reversal)`, `SetName`, `BeginGroup`, `EndGroup`, `Pause`, `Resume`, `SetLimit(optional n)`, `SetMergeId`, `Undo`, `Redo`, `CanUndo`, `CanRedo`, `UndoTitle`, `RedoTitle`, `SetClean`, `RemoveAll`, `IsClean`, `OnChanged`, `AddMenuItems(menu)` |
| `PromptDialog`, `MessageDialog` | `Show` with `std::optional<std::reference_wrapper<Window>>` owner and buttons of title, role and value; `OnAnswer(handler(optional value))`; `MessageDialog::OnDismissed` |
| `TextField`, `TextArea` | `SetJoinsUndo(bool)`, true by default (R51) |
| `OwnedFd`, memory port | R58, R59 |

The design gives the exact names; R37 holds for each.

### Stock widgets

| Part | Default look |
| --- | --- |
| Toolbar | a row 40 high, padding 0 8, gap 8, children centered; with an edge line, a horizontal separator along its bottom |
| Status bar | a row 24 high, padding 0 8, its text in `font.body`, `text.secondary`, one line ending in an ellipsis; with an edge line, a separator along its top. Now: toolkit-polish R26, R45: the full-width bar is 22 high when small and 32 when large, its text and messages in `font.body`; the short bar is 22 high, padding 0 8, `text.secondary`, fill `panel`, a 1-unit `line` border on its top and trailing edges and radius 6 at its top trailing corner only |
| Breadcrumb bar | segments, `›` and `…` as Files' path bar draws them today |
| Search field | 160 wide unless set: a field, and while it holds text a `×` button 20 × 20 at its end, the field shrinking to make room |
| Separator | 1 unit across, `separator`, inset 0 |
| Tab view | a strip 32 high of its tabs from the start, each padding 0 12, its title in `font.body`, `text.secondary`, the selected one `text.title` over a 2-unit `accent` line; a separator along the strip's bottom; the content below it filling the rest |
| Pop-up menu | desktop's Menus section |
| Link | its text in `font.body` and `link.text`, or `link.visited` once visited (R73), underlined 1 unit, no fill or border; one line ending in an ellipsis when wider than its box, as the status bar's text; the focus ring as a button's; disabled in `text.secondary` (Now: toolkit-polish R11: disabled in the shared disabled color, `link.text.disabled` and `link.visited.disabled`, both `ink-disabled`) |

### Cursors

The pointing hand is a smooth, curved hand, in units, y down, from the
hotspot (0, 0) at the top of the fingertip, filled in `cursor.fill` with a
1-unit `cursor.border`, its curves sampled so that no flattened segment
departs from the true curve by more than a quarter of a device pixel at
any scale. Its outline, in SVG path syntax:

```
M -2 2 A 2 2 0 0 1 2 2 L 2 8.2 C 2 6.6 5 6.6 5 8.2 C 5 6.9 8 6.9 8 8.6
C 8 7.6 10.6 7.6 10.6 9.4 L 10.6 14 C 10.6 17.2 9 19 6.5 19 L -0.5 19
C -2.6 19 -3.6 18 -4.6 16.4 L -7.2 12.4 C -8 11.2 -7 9.7 -5.6 10.4
L -2 12.6 Z
```

Three inner knuckle strokes in `cursor.border`, 0.8 units wide with round
caps: (2, 8.2) to (2, 10.2), (5, 8.2) to (5, 10.6) and (8, 8.6) to
(8, 10.6). Its bounds are the outline grown by the border, about (−8.5,
−1) to (11.6, 20). A change to or from it damages the old shape's
bounds and the new one's.

### Theme additions

| Kind | New |
| --- | --- |
| Token | `danger`: `#d23f31` light, `#e5534b` dark; `link`: `#1f5bd6` light, `#6fa0f5` dark; `link-visited`: `#7a3fc4` light, `#b48cf0` dark; `danger-hover` and `danger-press`, `danger` 10% mixed with white and with black (`#d65246`, `#bd392c` light; `#e8645d`, `#ce4b43` dark) |
| Color | `separator` (`line`); `button.destructive.fill` (`danger`), `.fill.hover` and `.fill.pressed` (`danger` 10% lighter and 10% darker), `.text` (`on-accent`); `link.text` (`link`), `link.visited` (`link-visited`) |

### Manifest

desktop's Manifest gains, each optional, display text:

| Property | Rule | As AppKit or libadwaita has it |
| --- | --- | --- |
| `version` | 1 to 32 bytes | `CFBundleShortVersionString` |
| `build` | 1 to 32 bytes | `CFBundleVersion` |
| `developer` | 1 to 64 bytes | `developer-name` |
| `summary` | 1 to 255 bytes | `comments` |
| `copyright` | 1 to 128 bytes | `NSHumanReadableCopyright` |
| `website` | 1 to 255 bytes starting `https://` | `website` (AppStream `homepage`) |
| `support` | as `website` | `support-url` (AppStream `help`) |
| `issues` | as `website` | `issue-url` (AppStream `bugtracker`) |
| `license` | 1 to 64 bytes | `license-type` (AppStream `project_license`) |
| `credits` | 1 to 512 bytes | the `Credits` file; `developers` |

(source: research/about-windows.md)

Another value is `invalid <property>`; the 4 KiB limit holds.

### About window

320 wide, as tall as its content needs and at least 220, a column centered
both ways, padding `card.padding`, gap `card.gap`, fill `card.fill`: the
app icon 48 × 48 (R29); the name in `font.title`, `text.title`; then, each
in `font.body`, `text.secondary`, wrapping, and left out when absent:
`Version <version> (<build>)` (`Version <version>` or `Version <build>`
with only one, as AppKit shows it), the developer, the summary, the id,
the copyright, `Website: <website>`, `Support: <support>`, `Report an
issue: <issues>`, the URL in each a link (R72) to it, `License:
<license>`, `Credits: <credits>`.

### Demo window

Now: toolkit-showcase Demo window (R28 to R33): the root is a split view of a
stack sidebar and a page stack of eight pages, in place of the tab view.

toolkit-demo's Demo window keeps its title, sizes and minimum; its root is
a tab view, with no padding, of two tabs:

- **`Basics`**, selected first: the earlier root column, unchanged, so its
  `Type something` field still takes the focus first (toolkit-demo R23).
- **`Parts`**: a column, gap 0: a toolbar with an edge line (a `Pop-up`
  button opening a pop-up menu of `First`, `Second`, a separator and a
  disabled `Third`; a search field growing to the rest); then a column
  growing to the rest, padding `card.padding`, gap `card.gap`: a breadcrumb
  bar of `Home`, `Documents`, `Projects`, `Solibre`, `Notes` most shown 4; a
  separator; a row of an app icon of the demo, 48, and an icon tile of it,
  fill `dock.running`, which a click leaves as it is; a row of buttons
  `Show Inspector` and `Show Dialog`; a row of the button
  `Show Options Window`; the link `solibre.example` of
`https://solibre.example/`, tracking visited, with no handler; every row's children `shrink` 0, so each fits the
  minimum width; then a status bar with an edge line reading `Answer:
  <answer>, search: <text>`, `<answer>` being `none` until the pop-up menu
  or the dialog first answers, then the picked item's title, `Delete`, or
  `none` for nothing chosen, and `<text>` the search field's text.

`Show Dialog` shows a prompt dialog owned by this window, titled `Toolkit
Demo`, with the text `Delete the sample item?` and the buttons `Cancel`
(cancel role) and `Delete` (destructive role). `Show Inspector` opens the
panel window `Inspector`, 240 × 200, holding a body label `Count: <n>` of
the count, padded `card.padding`. `Show Options Window` opens the window
`Options`, 320 × 160, the close button only, not resizable, holding the
body label `Close button only, fixed size`, padded `card.padding`. Each
`Show` button, while its window is open, raises and focuses it instead; for
`Show Inspector` that is nothing to do, since a panel window already stays
above the demo's windows and the app can't raise one (R14).

The demo's menus are its app menu, then `Edit`, holding the ready-made
Undo and Redo (R50).

### Reference cases

| Case | Draws |
| --- | --- |
| `parts` | the demo's window, `Parts` selected, drawn from the app's tree (the search field as the app made it) |
| `parts narrow` | the same at the window's minimum, 360 × 480 |
| `pop-up menu` | the `Parts` tab's pop-up menu open, `Second` hovered |
| `about window` | the demo's About window, and one with every optional value |
| `destructive dialog` | the `Parts` tab's dialog |
| `empty trash` | Files' Empty Trash dialog |
| `about` (desktop) | About Solibre only |
| `demo light`, `demo dark`, `demo narrow`, `demo scale 2` (toolkit-demo) | retaken: the demo's window with its tab strip, `Basics` selected; `demo-boxes.txt` rewritten from it |

Every other reference case keeps an unchanged look.

Now: toolkit-showcase R43 (Reference cases): `parts` and `parts narrow` go,
the demo having no tab strip; `pop-up menu`, `about window` and
`destructive dialog` are retaken from the new pages (the Controls page's
`Pop-up`, the Windows & dialogs page's `Show Dialog`).

### Smoke test

Now: toolkit-showcase R44 (Smoke test): `demo parts` is a click on the sidebar's
`Windows & dialogs` row, `dialog above` clicks `Show Dialog` on that page and
then that row, `panel hides` clicks `Show Inspector` on it, and `demo undo`
clicks the `Behavior` row before `Count`; their references are retaken.

Retaken: `about-demo` (`app about`, now the demo's own window), and every
reference of the demo's window, whose content now sits below the tab
strip: toolkit-demo's `demo-*`, `frozen-*` and `killed-hover`, with
`demo-boxes.txt`; and every reference showing the bar while the demo is
focused, now titled `Toolkit Demo  Edit`: desktop's `focus-demo`,
`app-menu`, `hung-menu` and `frozen-menu`. `desktop-boxes.txt` is
unchanged, its case drawing Files focused. Also retaken, because they show
the demo's window behind or beside the window they test, which now has its
tab strip, or place a window one cascade step further along (the windows the
new rows open count toward the cascade): desktop's `about-solibre`,
`dock-launched` and `system-menu`; Text Editor's `editor-hung`,
`editor-notes`, `editor-saved` and `editor-typed`; Files'
`files-documents`, `files-home`, `files-quit`, `files-trash` and
`files-two`; System Settings' `settings-dark`, `settings-dark-focused`,
`settings-hung` and `settings-light`; Spreadsheet's `sheet-edited`,
`sheet-hung`, `sheet-resumed` and `sheet-sums`. No window of these is meant to
look different; only its place or its neighbor changed. The rows and their
regions are otherwise unchanged.
Now: controls-state-in-app-part-1 R19: `settings-hung` is gone; the row
`settings hung` compares with `settings-dark`.
New boot 2 rows after `app about`:

| Label | Sends | Passes when |
| --- | --- | --- |
| `demo parts` | a click on the demo's `Parts` tab | `demo-parts` within 5 seconds |
| `dialog above` | a click on `Show Dialog`, then on the `Parts` tab's toolbar | `dialog-above`: the dialog above the demo's window, within 5 seconds |
| `panel hides` | a click on the dialog's title bar, then Escape; a click on `Show Inspector`; a click on Files' tile; a click on the demo's tile | `panel-shown`; `panel-hidden` (Files focused, no panel window); `panel-shown-again` (the pointer on the demo's tile); within 5 seconds each |
| `demo undo` | a click on the Inspector's title bar and Escape (the demo keeps its one window for the rows after); a click on the `Basics` tab, then on `Count`; Super+Z | the count up 1, then back, within 5 seconds each |

### Limits

| Limit | Value |
| --- | --- |
| Watched descriptors | 64 per application |
| Pop-up menus | one open per app; 32 items (Now: file-tracking R42: any number), titles 1 to 64 bytes, shortcut texts at most 16; at most 480 units wide |
| Undo steps | none by default; a set limit 1 to 1,000 per stack |
| Tabs | 1 to 16 per tab view, titles 1 to 32 bytes |
| Undo step names | 1 to 59 bytes of display text |
| Panel windows and dialogs | among the app's 256 windows |
| `about` kept for a busy or hung app | one |

### Edition layout

The toolkit's bundle gains `libraries/org.solibre.toolkit/0/icons/` (dir
0755) holding `app-1x.pam` and `app-2x.pam` (file 0644); the desktop's
`icons/` and its two files go.

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor or
  limit lowered, as desktop Q1 says, over the new and changed code.
- **Q2:** The audit's harnesses cover `app` version 8 and `worker` version 7,
  the messages of R14 and [App interface](#app-interface) included, and the
  manifest harness the keys of R31.
- **Q3:** Every window not named in [Reference cases](#reference-cases) or
  [Smoke test](#smoke-test) keeps an unchanged look.
- **Q4:** Registering a held undo step the app makes (Typing steps as R51
  says), and Undo and Redo of a stack, Spreadsheet's included, never
  abort or lose a step for want of memory: tests fail each allocation in
  turn and find the stack and the app's state as they were, or the step
  wholly undone or redone.
- **Q5:** `make smoke-test` stays within the limit earlier specs set, and
  every frame-time bar of earlier specs holds.

## Constraints

- C++23, `-fno-exceptions`, no RTTI; the toolkit's public API only, in apps
  and the desktop; the toolkit depends on no app or library above it
  (ADR 0021).
- Vendor sources are never modified; American spelling in new code and
  text; "service", never server or daemon; each bundle's docs in its
  `docs/`.
- The worker's text history stays in the worker (text-editor R8).

## Assumptions

- Files' fields, and Spreadsheet's edit field and formula bar, stay out of
  their stacks (R51), so files-app R12 and spreadsheet R23 hold unchanged.
- Empty Trash's Enter does nothing, as Files' window does today; the
  destructive button isn't the default.
- A dialog owned by the app stacks as an ordinary window, as today.
- The app's own `Close` of a dialog calls no handler, as today.
- Minimize and zoom are accepted and draw nothing (R10), so apps asking
  for them now get them once the OS supports them.
- An icon tile's name is its accessible label only, the dock showing no
  names (gui.md's Deferred).
- The list's Up and Down stay the apps' own; only Home, End, Page Up and
  Page Down move into the toolkit.
- A click's modifiers are those held as it is made, its release or key.
- Unattended decision (fix round 1): `Show Inspector`, clicked while the
  Inspector is open, sends no raise: a panel window stays above its app's
  normal windows (R11) and `Window::Raise` gives `kOutOfRange` for any kind
  but normal, as the worker refuses a raise of any other (R14). Not chosen:
  letting the worker accept a raise of a panel window, a protocol change
  for a window that is on top already.
- Unattended decision (fix round 1): a pop-up menu's `Show(anchor)` gives
  `kOutOfRange` for an anchor in a hidden box (a tab view's page that is not
  selected, R70), which has no box; and the toolkit sends an `open-pop-up`
  after the transaction of the same turn (the desktop's other requests stay
  in it, desktop R51), so an anchor made in that turn has been committed
  when the worker reads the request. Not chosen: making the worker queue the
  request, which changes the worker's protocol rules for one app mistake.
- Unattended decision (fix round 2): a pop-up menu shown in a turn in which
  its owner then closes, or its anchor is then removed or hidden, is never
  sent: the worker checks owner and anchor against what it has committed, which
  the turn's transaction has changed, and ends an app for a request that
  fails. The toolkit answers such a menu with none, in a later turn, as the
  worker answers a menu for a window without keyboard focus (R26). Not chosen:
  sending the request before the transaction, which fails the anchor made in
  the same turn (round 1), and a worker that refuses with an answer, a protocol
  change for one app mistake.
- Unattended decision: the rows a list's Page Up and Page Down move by
  (R7) are taken from the rows the worker wants held, a third of them (it
  wants from a box above the shown rows to a box below), at least 1, since
  the toolkit is told no box size. Near either end of a list the range is
  clamped and the page is smaller. Not chosen: a `shown` count added to
  `rows-wanted` (a protocol change outside this task's batch), or the app
  giving a page size.
- Unattended decision: a panel window's owner is not sent in `create-window`
  (R11, R14): panels stack by kind, so the toolkit closes the panel with its
  owner itself, and refuses an owner that is not a normal window of the app
  whose creation an earlier turn sent. Not chosen: sending the owner, which
  the display would stack the panel as a dialog by.
- Unattended decision: a list's keys take a press even when they change
  nothing (no rows, the last row already selected), and `OnSelected` is called
  for each (R7). Not chosen: calling it only when the selection changes.
- Unattended decision: a press raises a panel window within its layer, the
  last raised topmost (R13), as any window and macOS's floating panels.
  Not chosen: the newest always topmost.
- Unattended decision: a Typing step is always a step of its own (R44), so
  Undo removes the same text whether or not the app was busy. Not chosen:
  a busy app's catch-up joining its Typing steps and app steps into one.
- Unattended decision: the worker ends a joined field's typing run when it
  sends the app other input (R51), so typing after a click is a new Typing
  step. Not chosen: the toolkit doing all merging from one report per edit,
  which would spend the worker's bounded history a keystroke at a time.
- Unattended decision: a reversal registers at most one reversal no larger
  than itself while Undo or Redo runs (R49), so neither can fail half way.
  Not chosen: any number, falling back to allocating mid-Undo; a typed
  undo and redo pair registered together.
- Unattended decision: a step stopped part way by a reversal that changed
  nothing keeps what ran as its redo (R48). Not chosen: dropping it all,
  which leaves the changes that ran with no way back.
- Unattended decision: the memory port's `Allocate` gives an empty
  `std::optional` when it can't, never a null pointer (ADR 0023). Not
  chosen: `std::expected` of it, which would make `memory.h` name the
  toolkit's `error.h`; an exception to ADR 0023 keeping malloc's null.
- Unattended decision: a Spreadsheet step holds the cells and values its
  change displaced, prepared as ADR 0020 stages each change, and Undo and
  Redo swap them back, taking no memory (R49, R54), so no step is lost
  and spreadsheet R49 holds. Not chosen: a third reversal outcome,
  `kNoMemory`, putting the step back and Undo failing, which keeps the
  step but lets Undo need memory it didn't hold; dropping the step, which
  weakens R49 and Q4; reserving a size for the reversal's own work at
  registration, which costs as much as the displaced cells yet still
  recalculates at Undo.
- Unattended decision: every step R48 drops loses the clean mark (R47),
  so a reversal that changed nothing can never leave the stack clean over
  a change. Not chosen: losing it only when the mark is at or below the
  new place, a rule with cases that still read clean wrongly after a part
  run.
- Unattended decision: the worker ends a joined field's run before every
  message to the app but a named few (R51), so the rule has one door and
  a new message kind can't skip it; modifier keys alone don't end it, so
  a capital letter doesn't split a Typing step. `undo-asked` doesn't end
  it: text typed just after Super+Z joins the step being undone rather
  than making that Undo answer `stale` and do nothing. Not chosen: a list
  of the messages that end a run; `undo-asked` ending it.
- Unattended decision: a step no input caused may have text typed just
  before the app's `text-break` arrives join the run under it (R51), a
  known limit no app of this task meets. Not chosen: the toolkit
  splitting worker steps, which the worker's history can't do.
- Unattended decision: a Typing step that comes while an explicit group
  is open goes above that group's step when it closes, and pausing
  doesn't apply to it (R44), since the worker has already made the edit.
  Not chosen: placing it below the open group, out of the user's order;
  pausing it, which leaves typed text not undoable.
- Unattended decision: a pop-up menu is at most 480 units wide, longer
  texts ending in an ellipsis, and one taller than the screen shows its
  top part (R24); it belongs to the window it is shown in, which must
  have keyboard focus (R26). Not chosen: no widest size, which lets a
  menu the spec allows fail as a protocol error; scrolling a tall menu,
  which needs the deferred keyboard navigation of menus; any of the app's
  windows having focus, which leaves "its window closing" unclear.
- Unattended decision: when an Undo or Redo picked from the ready-made
  items gives `kNoMemory` (R49), nothing is shown and the step stays for a
  later try. Not chosen: an alert, which would itself need memory the app
  hasn't got; dropping the step, which R49 and Q4 rule out.
- Unattended decision: the toolkit's socket, when the app ends, shuts down its
  sending side and reads what the worker sent until it ends or 300 ms pass, so
  the app's close never holds an unread packet. Linux resets the peer of a
  seqpacket socket closed with unread data, and the worker then loses the
  app's last packets (a `destroy-window` and its commit), so a window stayed
  `unresponsive` after a quit (the boot 2 flake). Not chosen: the worker re-
  reading after a reset (it cannot, the queue is dropped), and the worker
  sending nothing after `quit` (a ping the protocol wants).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-16 | R74, Cursors | The pointing hand is a smooth curved outline with three inner knuckle strokes, replacing the polygon | user request, approved 2026-12-16 |
| 2026-12-16 | Cursors | The hand's bounds grow every side by the full border, (−8.5, −1) to (11.6, 20), and its curves' sampling has a measure: within a quarter of a device pixel | spec-reviewer-spec-4 1 and 2 |
| 2026-12-16 | R51 | An app's own step ends every joined field's typing run; a Typing step the stack can't hold is not on the stack and its older neighbors answer `stale` | spike: without the break typed text merged under an app step and the stack's order was wrong; a registered step can't be refused after the worker has applied the edit |
| 2026-12-16 | R44 | A Typing step is always a step of its own, so R52's typing meanwhile makes the same steps | spec-reviewer 9, bug-reviewer 2 (spike-1) |
| 2026-12-16 | R51 | The worker also ends a joined field's typing run when it sends the app other input | architecture-reviewer 3 (spike-1): `text-break` alone races typing |
| 2026-12-16 | R47 | The clean mark is lost when a step between the place and the mark is dropped unrun or a Typing step isn't held | bug-reviewer 1 (spike-1): Text Editor could read clean over unsaved text |
| 2026-12-16 | R48 | A step stopped part way keeps what ran as its redo | spec-reviewer 14, bug-reviewer 4 (spike-1) |
| 2026-12-16 | R49, Q4 | Covers steps the app registers; a reversal registers at most one reversal no larger than itself during Undo or Redo | spec-reviewer 13, bug-reviewer 5, resource-leak-reviewer 4 (spike-1) |
| 2026-12-16 | R13 | Panel windows stack last raised topmost | spec-reviewer 11 (spike-1) |
| 2026-12-16 | R28 | A pop-up menu's separators are a look the worker draws, not the widget | spec-reviewer 10 (spike-1): ADR 0027 builds menus in the worker |
| 2026-12-16 | App interface | The undo row names the app's break of a typing run | spec-reviewer 16 (spike-1) |
| 2026-12-16 | R49, R54, Q4 | A reversal takes no memory but its held room; Spreadsheet's steps hold their change prepared and swap it back; an Undo or Redo that can't hold its room gives `kNoMemory` before running; "larger" is the closure's stored size | spike-2: spec-reviewer 1, bug-reviewer 1, architecture-reviewer 6, resource-leak-reviewer 1 (Spreadsheet's reversal allocated in `Sheet::Commit`); spec-reviewer-spec-5 4 |
| 2026-12-16 | R47 | Every step R48 drops loses the clean mark | spike-2: bug-reviewer 1; spec-reviewer-spec-5 1 |
| 2026-12-16 | R51 | The messages that don't end a typing run are named, every other one ends it; modifier keys alone don't; a step no input caused may have in-flight typing join under it | spike-2: spec-reviewer 2, 3, bug-reviewer 2, 3, architecture-reviewer 1; spec-reviewer-spec-5 2, architecture-reviewer-design-3 1, 2 |
| 2026-12-16 | R44 | A Typing step during an open group goes above it; pausing doesn't apply to it | spike-2: spec-reviewer-spec-5 3 |
| 2026-12-16 | R24, R26, Limits | A pop-up menu is at most 480 units wide, a taller-than-screen one cut at the bottom, and it belongs to its own window | spike-2: spec-reviewer 4, 5, security-reviewer 2 |
| 2026-12-16 | App interface | The undo row lists merged, stale and cleared | spike-2: spec-reviewer-spec-5 5 |
| 2026-12-16 | Assumptions | The memory port's optional `Allocate` recorded as an unattended decision | project-docs-reviewer 1 (spike-1); spec-reviewer-spec-5 6 |
| 2026-12-16 | R50 | An unnamed step is one never named; an empty name is `kOutOfRange` | spec-reviewer 15 (spike-1) |
| 2026-12-16 | Assumptions | An Undo or Redo item's `kNoMemory` shows nothing, the step staying (unattended decision) | approve-2: architecture-reviewer 2 |
| 2026-12-16 | R47, App interface | `RemoveAll` destroys every step, so an app that replaces what its steps change (Spreadsheet's sheet) empties its stack | builder (batch 4, entry 4.8): R54's "empties the stack" needs it |
| 2026-12-16 | R2, R54 | Spreadsheet's "Undo restores inputs, not values" assumption gains a Now line; the swapped-back values are those before the change | approve-2: project-docs-reviewer 1 |
| 2026-12-16 | R27 | The desktop's menus take R24's 480-unit cap and ellipsis, stated in desktop Menus' Now line | approve-2: project-docs-reviewer 2 |
| 2026-12-17 | R39, R40 | A prompt with no cancel button answers none for Escape and the close button (R38), and the owner closing answers none for both dialogs, calling the handler; `Close` calls none (unattended decision; the document layer maps none to its Cancel button) | builder (batch 5, entry 5.8) |
| 2026-12-17 | Theme additions | Tokens `danger-hover` and `danger-press` hold the destructive button's lighter and darker fills, as `accent-hover` does (unattended decision; not chosen: a role syntax with a shade) | builder (batch 5, entry 5.7) |
| 2026-12-17 | Assumptions | Unattended decisions: a list's page is a third of the rows the worker wants; a panel window's owner is not sent and it closes with its owner in the toolkit; a list's keys take a press that changes nothing | builder (batch 5, entries 5.2, 5.4) |
| 2026-12-17 | R29, R30 | `AppIcon`'s size is the side it is drawn, the icon's files staying 48 units across and scaled to it (the cache's 48-unit limit is on the files); a size outside 16 to 256 at construction draws 48 across, `SetSize` giving `kOutOfRange`; `IconTile`'s fill is `dock.tile` until set (unattended decisions; not chosen: icon files authored at 256 units, over the 40 KiB file limit, or a failing constructor) | builder (batch 6, entry 6.7) |
| 2026-12-17 | R33 | `SetAboutOptions` is ranged as R31 is; a link's line over 40 characters stacks its URL under its text (the issues line overflowed the 320-unit window); the height is estimated from the lines (unattended decisions; not chosen: a `fit content` window size, a protocol change outside this task) | builder (batch 6, entry 6.9) |
| 2026-12-17 | R9 | Files' folder list takes the selection from the toolkit list: the browser reads and sets it through a `RowSelection` port, the row held for the next list between a new arrangement and the list built for it; the list's keys never select the row of more items, the last entry taking its place; Text Editor's Save window keeps the list's keys off, its name field taking the text; Text Editor's and Spreadsheet's file windows no longer take a clock | Unattended decision (build batch 7 entry 7.5): the toolkit list owns the selection, as the orchestrator chose, so no copy of it is kept. |
| 2026-12-17 | R7 | Only another list that has its keys on makes `SetKeysEnabled(true)` give `kOutOfRange`: a search field or other node that takes keys no longer does | unattended: Files' toolbar search field (7.6) would have switched the folder list's keys off; R7 forbids only a second list |
| 2026-12-17 | R39 | A dialog gives a `DialogHandle` (weak) whose `Raise`, `Close` and `IsOpen` do nothing once the dialog is gone; Files keeps one, not a raw pointer (unattended: Empty Trash picked between the dialog window closing and its answer would raise a dead dialog) | main agent, batch 8 |
| 2026-12-17 | R50, R53, R56 | The document layer's Edit menu is the ready-made items (`UndoStack::AddMenuItems`), reading `Undo <name>` and `Redo <name>` of the focused document's stack; the stack's `OnAsked` gives a document's own `Undo` and `Redo` the asks, so an override (Spreadsheet's, with an edit open) still applies (batch 4 carry-over, design: the Edit menu from `AddMenuItems`) | builder (batch 8) |
| 2026-12-16 | R56 | Edited follows the clean mark, retyped saved text staying edited | project-docs-reviewer 6 (spike-1, carried from design-2); built with batch 8, Text Editor |
| 2026-12-18 | R75, Toolkit API | `RunApplication` and `ShowDocumentWindow` are the toolkit's, so Text Editor, Spreadsheet and the demo each stop keeping a copy of the run's connect, start, loop and failure lines and of the document window's make-and-close | builder (batch 9): batch 8's jscpd ignore blocks hid the copies |
| 2026-12-18 | R62, Toolkit API | The demo's `Parts` tab shows the app icon and icon tile as the Demo window says; `files::FolderChooser` stays in Files' `browse/` (the design's entry headers), moving it needs the folder source and pins that shared-file-parts moves | main agent, batch 9, unattended |
| 2026-12-18 | Reference cases | `parts` is drawn from the app's tree, the search field empty: the text typed into a field is the worker's, which a tree image cannot show; the status text that follows the search is a test of its own | builder (batch 9): R62, R64 |
| 2026-12-18 | Smoke test | `panel hides` clicks the dialog's title bar before Escape: the click on the owner's toolbar leaves the keyboard with the owner (R12), so Escape went to the demo | builder (batch 9, part 2) |
| 2026-12-18 | Smoke test | `demo undo` first closes the Inspector (title-bar click, Escape): a panel window left open made the demo count two windows, failing `files quit` and `hung quit` | builder (batch 9, part 2) |
| 2026-12-18 | Smoke test | The third check of `panel hides` has a reference of its own, `panel-shown-again`: the pointer and the focus differ from the first `panel-shown`, so one reference could not match both | builder (batch 9, part 2) |
| 2026-12-18 | R7 | R7 says a page is what the Assumptions define (a third of the rows the worker wants held), as the code does | spec-reviewer (rebuild-1) |
| 2026-12-18 | R65, Smoke test | Named each retaken boot 2 reference outside the demo's own, with its cause: the demo's window behind or beside them now has its tab strip, and the windows the new rows open move the cascade one step | spec-reviewer (rebuild-1) |
| 2026-12-18 | R75, Toolkit API | `RunApplication` also runs Files, System Settings and the desktop, the failure line's `made` noun defaulting to `window` and the desktop naming its `menu bar`, so the four copies of the failure-line rule go | architecture-reviewer (rebuild-1) |
| 2026-12-18 | Demo window, R26, Assumptions | `Show Inspector` while open sends no raise; `Show(anchor)` refuses an anchor in a hidden box; an `open-pop-up` goes after the turn's transaction | bug-reviewer, test-reviewer (rebuild-1), unattended |
| 2026-12-18 | Assumptions | The socket drains what the worker sent before it closes (the boot 2 flake's cause and fix) | boot 2 `frame time at scale 2` failed 1 run in 12 |
| 2026-12-19 | R26, Assumptions | R26's refusals name a widget in a hidden box and a window closing in the turn; a show whose owner closes or whose anchor goes in the turn is answered none and never sent | bug-reviewer, spec-reviewer (rebuild-2), unattended |
| 2026-12-20 | R17 | `Watch` also takes a borrowed `int` descriptor | config R9, ADR 0028 |
| 2026-12-22 | Out of scope, R9, R62 | A `Now: file-libraries R8, R9, R5` line: Files' `browse/` is the file-operations and file-chooser libraries | file-libraries R27 (build batch 5, entry 5.4) |
| 2026-12-22 | R14 | A `Now: toolkit-showcase Q2` line: the `app` interface is version 9 and `worker` version 8 | toolkit-showcase Q2 (build batch 1, entry 1.2) |
| 2026-12-23 | R24 | A `Now: toolkit-showcase R17, R25` line: an item may be checked, and a menu may open beside a widget | toolkit-showcase R17, R25 (build batch 2, entry 2.7) |
| 2026-12-24 | R58 | A `Now: app-framework R31` line: the memory port and containers are the public memory library, `<solibre/memory/memory.h>` in `solibre::memory` | app-framework R26, R31 (build batch 1, entry 1.2) |
| 2026-12-24 | R62, Demo window, Reference cases, Smoke test | `Now: toolkit-showcase` lines already in the spec without a row: the demo window is a split view of a stack sidebar over the pages, the `parts` reference cases go, and `demo parts` is a click on the sidebar's row | docs-reviewer rebuild-1, toolkit-showcase R28 to R33, R43, R44 |
| 2026-12-24 | R43, R55, R57, `Window` and `UndoStack` rows of Toolkit API | `Now: app-framework R2 to R6` lines: the undo stack is the public undo library's, the items are `toolkit::AddUndoItems`, `Window` gains `OnClosed` | builder (app-framework batch 2) |
| 2026-12-25 | R20, Out of scope, Toolkit API (`StatusBar`), Stock widgets (Status bar, Link) | `Now: toolkit-polish` lines: the two status bar styles and sizes, the shown setting, the bars of Text Editor and Spreadsheet, and the Link's disabled color | toolkit-polish R41 (build batch 4, entry 4.3) |
| 2026-12-25 | R41, R43, R53, R60, R61, `Application` row | `Now: app-framework` lines: the chooser port and `Document` are the app framework's, Text Editor's choosers come from `MakeFileChoosers`, the R43 line names R43 to R52 only, and `Application::UndoStack()` gives an `undo::UndoStack` | project-docs-reviewer, spec-reviewer (app-framework rebuild-1) |
| 2026-12-29 | R24, R26, `open-pop-up`, Limits | `Now: file-tracking R42` lines: a pop-up menu holds any number of items, sent in batches after an `open-pop-up` with a `count` | file-tracking entry 33 |
| 2026-12-29 | R47, R49, R50, R60, App interface | `Now: file-tracking` lines: typing steps are the toolkit's, Open Recent, batched menu lists | file-tracking entry 26 (evidence fix) |
| 2026-12-29 | R44, R51 | `Now: file-tracking R40` lines: typing steps are the toolkit's, and a field or area kept out of every stack has a stack of its own | file-tracking entry 26 |
| 2027-01-01 | R14, Smoke test | `Now: controls-state-in-app-part-1` lines: the divider's width is the app's, and `settings-hung` is gone | controls-state-in-app-part-1 R23 |
| 2027-01-01 | R38 | A `Now: basic-widgets R37, R38` line: the progress dialog's cancel button, Escape and close button do otherwise | basic-widgets R46 |
