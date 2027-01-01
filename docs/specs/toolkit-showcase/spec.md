# Spec: toolkit-showcase

## Summary

The toolkit demo (`org.solibre.demo`) becomes a showcase of every public
toolkit widget: its two tabs give way to a sidebar of eight pages, each
laid out by one set of rules. The toolkit gains the parts that sidebar is
made of, as macOS, GTK and Qt split it: a `SidebarList`, a
`SplitView`, a `PageStack`, and a thin `StackSidebar` that builds a sidebar
from a page stack's pages, with compact and auto modes, headers, footer
rows, search and nested rows. It also gains three form controls, `Checkbox`
(with a mixed state), `RadioGroup` and `Select`, and a tooltip any widget
can show. A test keeps the coverage:
a public widget shown on no page fails it. The file-chooser library's
sidebar, in Files and the Save and Open windows, moves onto the sidebar
list with no visible change. The users are app authors, who learn the
toolkit from the demo, and Files, Text Editor and Spreadsheet users.

## Scope

**In scope:**

- The toolkit (`src/libraries/org.solibre.toolkit/`): the new widgets,
  tooltips, the pop-up menu's checked item, `ScrollView` scrolling to a widget, and their
  docs; the display's worker and core, and the `app` and `worker`
  interfaces, as far as the new widgets need them.
- The demo: its window, pages, eight page icons, manifest, docs and tests.
- The file-chooser library's sidebar (`views/folder_view.cc` and its
  `SidebarButton` core), with its tests.
- The icon theme `org.solibre.icons` (R40), the theme file, gui.md,
  `GLOSSARY.md`, the earlier specs R45 names, `docs/README.md`, the
  reference cases and the smoke test.

**Out of scope:**

- Any app but the demo using compact or auto mode, headers, footer rows,
  search, nesting or a split view: the first app that needs one adopts it
  then. Files' sidebar stays flat and 168 units wide, with no divider.
- A Color page and its widgets (ColorWell, Palette, ColorPicker), which
  come with the Image Editor work; no placeholder now.
- Submenus and keyboard navigation of menus, which stay in gui.md's
  Deferred. Checked items in the menu bar's menus are no longer out of scope
  (Now: toolkit-polish R46).
- Nesting deeper than one level; dragging rows to reorder them.
- A declarative layer and shared value models for widgets.
- The portal-based file chooser, which doesn't exist yet (phase C of the
  file work): the demo's File chooser section shows the in-app Save and
  Open windows only, which work on raw paths. The demo gains the portal
  chooser beside them when the portal lands.

## Definitions

Glossary terms are as `GLOSSARY.md` says, with this task's additions:
Sidebar list, Split view, Page stack, Stack sidebar, Checkbox, Radio group,
Select and Tooltip. toolkit-demo, toolkit-parts, files-app, file-libraries and
pinned-folders are the specs in `docs/specs/<name>/spec.md`.

- **Row kinds:** a sidebar list's rows are **page rows**, which can be
  selected; **child rows**, one level under a page row, its **parent**;
  **headers**, which can't be selected; and, in a stack sidebar, **footer
  rows**, pinned below the scrolling rows.
- **Modes:** a stack sidebar is **full** (icons and titles), **compact**
  (the strip of R17) or **hidden** (R19). In **auto mode** the split view's
  width picks the mode: at or above the app's **wide** threshold full,
  below it and at or above the **narrow** threshold compact, below that
  hidden.
- **Overlay:** the stack sidebar, full, drawn over the content pane's
  leading side, which R18 and R19 open.
- **Match:** a row matches the search text when its title or one of its
  keywords contains the text, ASCII letters compared without case and
  other bytes exactly.
- **Waits for the app:** happens when the app next handles the input, as a
  button's click and a tab view's switch do (toolkit-parts R70), while
  hover and pressed states show at once.
- **Flips at once:** the scene worker changes the control's state and draws
  it without the app, then tells the app, which may set it again, as a
  switch does (gui.md's Service-side behaviours).
  Now: controls-state-in-app-part-1 R1: no control flips at once. The state of
  a checkbox, a radio group, a switch and a divider's width are the app's.
- **Unchanged look:** a window's reference cases and smoke references match
  those of the base commit, 674ce2aa, within the comparers' tolerances,
  without being retaken, except where a control or field has focus: its
  focus color changes as [Stock widgets](#stock-widgets) says, and those
  references are retaken (R44).
- **Section:** a part of a demo page: a heading in `font.heading` and
  `text.title`, one line in `font.body` and `text.secondary` saying what it
  shows, then its widget, and a **caption** line under the widget for its
  output, `text.secondary`.
- **Now line:** a line `Now: toolkit-showcase R<n>: <the change>` under an
  earlier spec's requirement or section, with a change log row there.

## Requirements

### Sidebar list

- **R1:** A `SidebarList`, a class of its own apart from `List`, shows
  rows of an optional icon (a stock icon or an icon of the app's bundle, 16 units) and a title, filled
  `sidebar.fill`, the selected row in `sidebar.item.fill.selected`, and
  scrolls when its rows overflow it. At most one row is selected, or none;
  `SetSelected` of a header or a row it doesn't have gives `kOutOfRange`,
  the selection staying.
- **R2:** A click on a page or child row selects it and calls the app's
  selection handler with it, also when it is selected already; the
  selection and what it shows wait for the app. A click on a header does
  nothing. `SetSelected` calls nothing.
- **R3:** A header is drawn as [Stock widgets](#stock-widgets) says, can't
  be selected, and is skipped by the keys of R4.
- **R4:** The sidebar list is one stop in its window's Tab order and shows
  the focus ring on its selected row, or its first page row with none.
  While it has focus, Down moves to the next shown page or child row and
  Up to the previous, Home and End to the first and last, stopping at the
  ends; with none selected, Down moves to the first and Up to the last.
  The row moved to is selected, calling the handler as R2 does, except a
  parent in only-expands mode (R6), which takes the focus ring only.
  Right expands a collapsed parent and Left collapses an expanded one, or
  on a child row moves to its parent. A sidebar list's keys act only while
  it has focus, don't count toward `SetKeysEnabled`'s one list per window,
  and a press it takes reaches no other list of the window.
- **R5:** A page row with children shows a disclosure arrow at its start,
  pointing right while collapsed and down while expanded, its children
  indented 16 units under it while expanded. Rows start collapsed. A click
  on the arrow expands or collapses the parent and selects nothing.
  Collapsing a parent whose child is selected, in any way, keeps the
  selection and the shown page, draws the parent filled
  `sidebar.item.fill.selected` while the child is hidden, and moves the
  focus ring to the parent.
- **R6:** The app sets, per list, what a click on a parent's title does:
  **shows its page** (selects it, R2) or **only expands** (expands or
  collapses it, selecting nothing; Enter and Space on it do the same).
  Changing it keeps the selection. Selecting a child expands its parent.
- **R7:** While the list's search text is not empty, only rows that match,
  each parent of a matching child (expanded), and each header with a shown
  row under it are shown; with none shown the list shows `No matches` in
  `text.secondary`. An empty text shows every row again, with the
  expansion it had. The selection stays while its row is hidden.
- **R8:** Every change to the rows (added, removed, retitled, given another
  icon) shows at the end of the app's turn, the row of the same value
  staying selected if it is still there, else none; a list rebuilt after a
  pin change in Files is one.

### Split view and page stack

- **R9:** A `SplitView` shows a sidebar pane and a content pane side by
  side, with a 1-unit `separator` divider between them. Dragging the
  divider sets the sidebar pane's width, kept within the app's minimum and
  maximum (by default 160 and 320 units, the pane 200 wide), the divider
  following the pointer while the app is busy: the scene worker moves it
  and tells the app the new width, as it does a window's resize. The divider shows the
  left-right resize cursor while the pointer is within 3 units of it;
  while the stack sidebar is compact it can't be dragged and shows no
  resize cursor. Widths are refused as [Limits](#limits) says.
  Now: controls-state-in-app-part-1 R14 to R17: the toolkit sets the width
  from the pointer events of a drag, which the worker sends; a busy or hung
  app's divider doesn't move.
- **R10:** The app can collapse the sidebar pane, which then takes no width
  and shows no divider, and expand it again at its last width. While a
  stack sidebar is attached, its mode alone collapses and expands the
  pane (R19): the app's collapse or expand (`SetCollapsed`, either way),
  setting another sidebar and replacing the split view's content, which
  holds the page stack the sidebar watches, give `kNotPermitted`,
  changing nothing.
- **R11:** A `PageStack` holds 1 to 64 pages and shows one, the first unless
  set; the others are hidden as a tab view's unselected tabs are
  (toolkit-parts R70): drawn nowhere, taking no focus, a field in one
  keeping its text, caret and history, and a focused control in a page
  that is hidden losing the focus. `SetShown` of a page it doesn't have
  gives `kOutOfRange`.
- **R12:** `ScrollView` gains scrolling to a widget inside it, at the end of
  the app's turn after layout: the widget's top at the view's top, or as
  far as the content's end allows; a widget not in it gives `kOutOfRange`.
  A wheel inside a scroll view scrolls as toolkit-demo R38 says: the
  innermost scrolling widget under the pointer that can move that way.

### Stack sidebar

- **R13:** A `StackSidebar` over a page stack and a split view puts, in the
  split view's sidebar pane, from the top: the mode button (R18), the
  search field when the app turns search on, the sidebar list of the
  stack's pages, then a separator and the footer rows when it has any. It
  keeps the list's selection and the stack's shown page in step both ways:
  selecting a page row shows its page; selecting a child row shows its
  parent's page scrolled to the widget the app gave that child (R12).
- **R14:** The app gives each page row its title, icon, optional header
  (a page row added under a header the stack sidebar hasn't shown yet
  starts that header), keywords, and children, each child a title,
  keywords and the widget to scroll to.
- **R15:** A footer row is a page row of the stack or an action row; a
  click on an action row calls the app's handler and changes no selection.
  Footer rows are not filtered by search, and don't scroll. They are one
  more Tab stop after the list, Up, Down, Home and End moving among them
  as R4 says, with Enter or Space acting on the focused row as a click
  does. The stack sidebar has one selection: selecting a footer page row
  clears the list's selection, and selecting a list row clears the
  footer's.
- **R16:** The search field filters the list as R7 says on each edit. Enter
  in it selects the first shown matching page or child row, in list order,
  as a click does; with none, nothing. Escape in it empties it when it
  has text (toolkit-parts R22), and otherwise closes an open overlay.
- **R17:** In compact mode the sidebar pane is 48 units wide and shows, from
  the top: the mode button; a search button, when search is on; each page row
  as its icon only, the selected one filled `sidebar.item.fill.selected`,
  child rows not shown; each header as a separator; the footer rows as
  icons. Each row of the strip has its title as its tooltip (R47), shown
  beside the strip. A click on a page row with
  children opens a pop-up menu beside the strip of its children's titles,
  after the parent's own title and a separator when the parent shows its
  page (R6); picking one selects it.
- **R18:** The mode button at the top of the stack sidebar shows the other
  of full and compact: in place, the content pane changing width, unless
  the stack sidebar is in auto mode at a medium width, where it opens the
  overlay. In full or compact mode it also switches the mode the app set
  and calls the app's mode handler with it; in auto mode the set mode
  stays auto and the handler isn't called. Inside an overlay it closes the
  overlay. The search button opens the stack sidebar full the same way,
  with the search field focused.
- **R19:** In hidden mode the split view's sidebar pane is collapsed (R10)
  and a strip 40 units high above the content pane holds a 32 × 32 menu
  button at its start; a click on it opens the overlay.
- **R20:** An overlay is as wide as the pane's last full width, with a
  1-unit `separator` line along its trailing edge. Selecting a row, a
  click on an action row, Escape (R16), a click outside it in the window,
  and the split view widening to the wide threshold close it. Opening it
  focuses its list, or its search field from the search button; closing
  it gives the focus back to the button that opened it.
- **R21:** The app sets the mode: full, compact, hidden, or auto with its
  narrow and wide thresholds, narrow below wide, each 0 to 4,096 units,
  else `kOutOfRange`. In auto mode the mode follows each change of the
  split view's width, which waits for the app; a mode the mode button
  showed, or an overlay opened, at one width goes when the width crosses
  a threshold. In hidden mode there is no mode button.

### Form controls

- **R22:** A `Checkbox` is a 16 × 16 box and a text, of at most 4,096 bytes,
  beside it; a click on either, or Space while it has focus, flips it at
  once: off to on, on to off, mixed to on. The app sets any of off, on and
  mixed (a dash), and is told each flip with the new state. It takes focus
  and Tab as a switch does, and can be disabled.
  Now: controls-state-in-app-part-1 R6, R9: a click or Space reaches the app,
  whose toolkit flips the checkbox; `OnToggled` runs once after the last
  waiting one, only when the state then differs from the known one.
- **R23:** A `RadioGroup` holds 2 to 16 options, each a text of 1 to 255
  bytes, one per line, exactly one selected (the first unless set); a
  click on an option or its text selects it at once, telling the app. The
  group is one Tab stop, focusing its selected option; Down and Right
  select the next option, Up and Left the previous, wrapping at the ends.
  The whole group can be disabled. `SetSelected` of an option it doesn't
  have gives `kOutOfRange`.
  Now: controls-state-in-app-part-1 R6, R9, R11 to R13: a click or an arrow
  key reaches the app, whose toolkit selects, the arrows counted from the
  selected option over the enabled ones, and the focus follows the selection.
  Space on an option sends nothing.
- **R24:** A `Select` is a button showing its selected option's title and a
  down chevron. A click, or Space or Enter while it has focus, opens a
  pop-up menu of its options below it, the selected one checked (R25);
  picking one selects it, retitles the button and tells the app; nothing
  chosen changes nothing. Both wait for the app, as a pop-up menu's answer
  does. Its options are 1 to 32 titles and separators as a pop-up menu's
  items (Now: file-tracking R42: 1 or more, bound only by memory), each enabled or not, each with the app's value; it can be
  disabled. The first option added is selected unless set; with no option
  the button shows only its chevron and a click opens nothing.
  `SetSelected` of a value it doesn't have or of a disabled option, and
  `SetEnabled` of an index past the end or of a separator, give
  `kOutOfRange`, the selection staying; disabling the selected option
  keeps it selected. Up and Down on a focused, closed select select the
  previous and next enabled option, stopping at the ends, telling the app
  as a pick does. `PopUpMenu` stays the action menu, with no value of its
  own.
- **R25:** A pop-up menu item can be checked: a menu with a checked item
  leaves a 16-unit column before every title and draws `✓` in it on each
  checked item, in the item's text color. Menus with no checked item look
  as before.
  Now: toolkit-polish R46 to R49: a menu with a checkable item, not only a
  checked one, keeps the gutter on every item, so no title moves when a mark
  is set or cleared, and a menu bar menu may have one too.

### Tooltip

- **R47:** Every widget can be given a tooltip text, 1 to 255 bytes of
  display text; setting none removes it (toolkit-parts R37), an empty
  text is refused as [Limits](#limits) says, and a widget has none unless the
  app sets one (a compact strip's rows always have theirs, R17). Once the
  pointer has rested on a widget with a tooltip for 500 ms, the scene
  worker shows the tooltip inside the window, also while the app is busy:
  below the widget, 4 units under it, its leading edge at the widget's,
  moved to stay inside the window, above the widget when there is no room
  below; one line, cut with an ellipsis at the window's width. It goes when
  the pointer leaves the widget, on a press or a key, and when the widget
  is hidden; a disabled widget shows its tooltip too. Moving to another
  widget with a tooltip while one shows shows the new one at once.
- **R48:** The Controls page's Tooltip section shows a button `Hover me`
  with the tooltip `Tooltips show after a short pause.`, and the line under
  its heading says any widget can have one and that none shows unless the
  app sets it.

### Icons

- **R26:** The demo's bundle gains eight page icons, `text`, `controls`,
  `collections`, `layout`, `window-parts`, `windows`, `icons` and
  `behavior`, drawn as SVGs in the style of `icons/demo.svg` and built
  into 1x and 2x rasters as the demo's app icon is (ADR 0002); and two
  more the same way: `about`, the `About` footer row's icon, and
  `placeholder`, the Icons & images page's placeholder.
- **R27:** The stock icons gain `sidebar` (the mode button), `menu` (the menu
  button), `search`, `chevron-right` and `chevron-down`, in
  `org.solibre.icons`, built as the kind icons are (ADR 0031).

### The demo

- **R28:** The demo's window is titled `Toolkit Demo`, 900 × 640 units,
  minimum 360 × 480: a split view whose sidebar is a stack sidebar of
  [Demo window](#demo-window)'s pages over a page stack, in auto mode with
  thresholds 520 and 720, search on, and the footer row `About`, an action
  row that opens the About window. Its menus stay its app menu and `Edit`.
- **R29:** Each page is a scroll view of a column: the page's title in
  `font.title` and `text.title`, then its sections, a separator between
  each two. One example per line; widgets share a line only when they are
  variants of one thing, such as a normal and a disabled button; a
  widget's output is its section's caption, on its own line under it.
- **R30:** Each page row has one child per section of its page, titled as
  the section's heading, keyed by the class names it shows, so a search of
  `Switch` or `RadioGroup` finds its child under `Controls`.
- **R31:** At launch the `Text` page is shown, its row selected, and its
  `Type something` field takes the focus first (toolkit-demo R23), not the
  search field.
- **R32:** The Window parts page's Sidebar section has the switch `Selecting
  a page shows it`, on, which sets R6's option live, and the select
  `Sidebar mode` of `Automatic`, `Full`, `Compact` and `Hidden`, set to
  `Automatic`, which sets R21's mode live.
- **R33:** Every part stays usable at the minimum size: each line's children
  may shrink, or the line wraps, so no widget is cut off at 360 units wide.

### Coverage check

- **R34:** A native test fails, naming each class, when a **public widget
  class** shows on no demo page: every concrete class or class template in
  the toolkit's `include/` that derives from `Widget` or `Dialog`, and
  `PopUpMenu`, `Menu`, `MenuItem` and `FileChooser`. A class shows on a
  page when the page's built tree holds one, or for a window class when a
  button of the page opens one; `SplitView`, `PageStack`,
  `StackSidebar` and `SidebarList` count when the demo's window holds them, and `Menu` and
  `MenuItem` when the demo's menu bar holds them. Adding such a class to `include/`
  without a page showing it, or dropping a page's section, makes it fail
  with `<class> appears on no page`. It also fails with `tooltip appears on
  no page` when no widget of a page's built tree has a tooltip (R47).

### The file chooser's sidebar

- **R35:** The sidebar of Files and of the Save and Open windows is a flat
  sidebar list, 168 units wide, of the places, the pinned folders, then
  `Trash` where the window shows the Trash, each with its stock icon by
  role: no headers, footer, search, nesting, split view or compact mode.
  Its selected row is the shown folder's as today: the Trash's while the
  Trash is shown, else the first row whose folder it is, else none.
- **R36:** A click on a row, or its selection by R4's keys, shows its folder as a click on its button does
  today (files-app R6, R8, R14, R15, R20; file-libraries R6), the
  selected row included.
- **R37:** A pin added, removed, followed or dropped by any client changes
  every open Files window's and Save or Open window's sidebar at once
  (pinned-folders R36), the shown folder's row selected (R8).
- **R38:** Files and the Save and Open windows keep an unchanged look,
  hover and pressed states included; only their keyboard path through the
  sidebar changes, as R4 says, and their focus color, as Stock widgets
  says. files-app's sidebar requirements hold
  with "sidebar button" read as a row of the sidebar list.

### Docs, records and earlier specs

- **R39:** gui.md: the Task sequence gains row 12 `toolkit-showcase` (large:
  the sidebar list, split view, page stack and stack sidebar, checkbox,
  radio group and select, tooltips, the demo as a showcase of every widget,
  and the file chooser's sidebar on the sidebar list), `terminal` becoming
  row 13; the Layers table's toolkit row names the new widgets and
  tooltips; Service-side behaviours says checkboxes and radio groups flip
  at once, the worker moves the split view's divider (R9) and shows
  tooltips (R47);
  Deferred's "checked items" becomes "checked items in the menu bar's
  menus".
  Now: controls-state-in-app-part-1 R20: gui.md says checkboxes, radio groups
  and the split view's divider wait for the app, which decides them.
- **R40:** The toolkit's `docs/` covers every new widget and R12, R25 and
  R47 in its reference, a how-to for giving a widget a tooltip, a tutorial step or how-to that builds a window with a
  stack sidebar, and the explanation of the parts split (R1, R9, R11,
  R13). The demo's docs describe the pages, the sidebar's features and how
  to try the freeze. The file-chooser library's and the icon theme's docs
  name R35's list and R27's icons. The `Doxyfile` covers the new headers.
  `docs/README.md` links this spec's folder.
- **R41:** The file-chooser library's manifest names `org.solibre.demo` as a
  linker, and the file-operations library's too if the demo links it, so
  the demo's File chooser section shows the ready-made Open and Save
  windows (file-libraries R14).
  Now: adoption R2: those windows also show the pinned folders and follow
  their changes while open, from a Pins client with lead `demo: `
  (pinned-folders R39).
  Now: app-framework R17, R29: both libraries are public and the demo
  links both; it makes its windows over the file-chooser library's own
  `ChooserAnswers`, not the toolkit's.
- **R42:** Native tests cover R1 to R38, R47 and R48 against the toolkit's fake worker,
  the worker's scene tests and the core's tests: each refusal, each key of
  R4, R15, R16, R23 and R24, each mode change of R21 at both thresholds, and R7's
  shown rows for a search matching a child, a parent, a header's rows and
  nothing; and R47's delay, placement at each window edge and each way a
  tooltip goes.
- **R43:** The gate runs [Reference cases](#reference-cases); `make
  update-references` rewrites them.
- **R44:** Boot 2 runs [Smoke test](#smoke-test)'s rows; the references it
  names are retaken, and every other is unchanged.
- **R45:** Each earlier spec part this task changes gains a Now line:
  toolkit-demo R23, R24 and its theme's color roles (the ring and a
  focused field's border in the `focus` token, system-wide), R26 (the keys taken on a focused checkbox, radio
  group, sidebar list and select), Demo window, Accessibility roles,
  Reference cases and Smoke test; system-settings' Smoke test
  (`settings-dark-focused` retaken for the ring's color); files-app's and
  file-libraries' Window (a focused control's ring and a focused field's
  border are orange); toolkit-parts R62, Demo window,
  Reference cases and Smoke test; files-app R20 and Window (the sidebar
  list; R38's reading of "sidebar button" is recorded once there, for
  every files-app requirement that says it); file-libraries R14
  (R41); desktop's Smoke test references the design finds retaken; and
  each other the design finds, including the Smoke test of each spec,
  such as text-editor's or spreadsheet's, whose reference the design
  retakes for the focus color.
- **R46:** `make run` ends showing the desktop with every behavior of R1 to
  R38, R47 and R48 working under the host's mouse and keyboard.

## Interfaces

### Toolkit API

| Class | Calls |
| --- | --- |
| `SidebarList` | its own class, not a `List` style; rows of title, optional icon (stock or bundle), kind, value and children; `SetSelected`, `Selected`, `OnSelected`; expand and collapse; R6's parent option; search text |
| `SplitView` | `SetSidebar`, `SetContent`, sidebar width with minimum and maximum, `SetCollapsed` |
| `PageStack` | `AddPage(content)`, `SetShown`, `Shown`, `OnShown` |
| `StackSidebar` | made over a `PageStack` and a `SplitView`; page rows with header, icon, keywords and children; footer rows; search on or off; mode and thresholds, `OnModeChanged(handler(mode))` (R18); R6's parent option |
| `Checkbox` | `Checkbox(text)`, `SetText`, `SetState(off, on, mixed)`, `State`, `SetEnabled`, `OnToggled(handler(state))` |
| `RadioGroup` | `RadioGroup(texts)`, `SetSelected`, `Selected`, `SetEnabled`, `OnSelected(handler(index))` |
| `Select<T>` | `AddOption(title, value)`, `AddSeparator`, `SetEnabled(index, bool)`, `SetSelected`, `Selected`, `SetEnabled(bool)`, `OnChanged(handler(value))` |
| `PopUpMenu` | `SetChecked(index, bool)` (R25) |
| `ScrollView` | `ScrollTo(widget)` (R12) |
| `Widget` | `SetTooltip(text)`, `Tooltip` (R47) |

The design gives the exact names; toolkit-parts R37 (optionals) holds for
each.

Now: canvas-slider R20, R21, R23 (R12): `ScrollView` also gains `SetAxes`, which lets
it scroll both ways, and `SetKeepsCenter`; `ScrollTo` then also puts the
widget's left edge at the view's left, or as far as the content's end
allows.

### Stock widgets

| Part | Look |
| --- | --- |
| Sidebar list row | as Files' sidebar buttons draw today: 28 high, radius 6, padding 0 8, icon 16 and gap 8 (a row whose icon cannot be read keeps the icon's place, empty), title in `font.body` ending in an ellipsis |
| Header | 28 high, padding 12 8 4, its title in `font.window.title`, `text.secondary` |
| Compact row | 40 × 32, its icon centered; the strip padding 4 |
| Footer | a separator, then the footer rows, padding 8 |
| Tooltip | `font.menu`, `menu.text` on `menu.fill`, 1-unit `menu.border`, radius 4, padding 4 8; placed as R47 says, or for a compact row its leading edge 4 units right of the strip, centered on the row |
| Checkbox | box 16 × 16, radius 4, 1-unit `choice.border` (`ink-soft`) over a `choice.fill` (`panel`, the control's white); on and mixed filled `accent` with an `accent` border and a `✓` or a 2-unit dash in `on-accent`; gap 8 to its text in `font.body`. The control's own box draws no fill: only the mark box does |
| Radio option | circle 16 across, 1-unit `choice.border` over `choice.fill`; selected keeps its white fill and shows a 6-unit `accent` dot with white around it and an `accent` border (macOS style); gap 8 to its text; options 8 apart |
| Select | a button padding 0 8, its title in `font.body` and `chevron-down` 16 after it, gap 8 |

Disabled choices draw no fill (`choice.fill.disabled` is the new `clear`
token) and keep their border, a disabled checked box fills `disabled`, a
disabled selected radio option shows its dot and border in `disabled`, and
a disabled select draws as a disabled button does.
Now: toolkit-polish R11, R12: every disabled choice reads as disabled. An off
checkbox or radio option draws its border in the shared disabled color
(`ink-disabled`) with no fill; an on or mixed checkbox fills and borders in
it, its mark in `choice.mark.disabled`; a disabled on radio option's dot and
border are in it. A disabled select still draws as a disabled button does.
Focus rings are 2 units wide and 2 outside the box in the new `focus` token
(`#c85a00` light, 4.3 : 1 on white; `#f5a04a` dark, 7.4 : 1 on `panel`), the
accent's complement picked from the theme's orange icon family; a choice's
ring goes round its 16-unit mark, not its text. The orange is system-wide:
every focus ring of every control in every window, and a focused field's
border, takes its color from the one theme token `focus`, through the
roles `focus.ring` and `field.border.focus`; no widget, app or drawing
code names a focus color of its own.
Now: toolkit-polish R21, R24, R52, R55: a grid with a selected cell draws no
ring, its selected cell's outline being its focus indicator; a ring draws
above every other node of its window's content, below only a tooltip and an
overlaid node; and any widget's ring may be turned off by its app.
The theme gains the tokens `focus` and `clear`, font `heading` (Inter,
18, weight 600) and color roles each mapped to a token; the design names
them.

### Accessibility roles

The roles gain `checkbox` (labelled by its text, with its state),
`radio-group`, `radio`, `select` (labelled by its selected title),
`separator` for the split view's divider, and `heading` for a header. A
widget's tooltip is its accessible description.

### App interface

Each interface whose messages change goes up one version, keeping the
earlier version's messages, as toolkit-parts R14 did: at least a checked
pop-up menu item (R25), the roles above, a node's tooltip text (R47), and
the node kinds the design adds for the controls that flip at once (R22,
R23) and the divider (R9).

Now: controls-state-in-app-part-1 (App interface): `app` is version 14, and
`chosen` and `divided` are gone, as is `seen` of `set-choice` and
`set-divider`; the `choice` and `divider` node kinds are drawn only.

### Demo window

Sidebar order and headers: **Widgets**: Text, Controls, Collections, Icons
& images; **Structure**: Layout, Window parts, Windows & dialogs;
**Toolkit**: Behavior; then the footer row `About`. Sections, in order
(each a child row):

| Page | Sections: what each shows |
| --- | --- |
| Text | Label: `Title font` in `font.title`; a wrapping paragraph; a line cut with an ellipsis; `Hebrew שלום and Arabic مرحبا read right to left.` · Link: `solibre.example`, tracking visited · Text field: placeholder `Type something`, caption `You typed: <text>` · Digits field: placeholder `Digits only`, 160 wide · Search field: caption `Searching: <text>` · Text area: 120 high |
| Controls | Button: `Normal` and a disabled `Disabled`; `Delete` in `button.destructive.fill` · Switch: `Switch` and a disabled one, caption `Switch: on` or `off` · Checkbox: `Checkbox` and a disabled one; `All fruit`, mixed while some of `Apples`, `Pears`, `Plums` (indented 24) are ticked, its click ticking or clearing all three; caption `Ticked: <names>` or `none` · Radio group: `Small`, `Medium`, `Large`, `Medium` selected, 32 units from a disabled group `On`, `Off`, both aligned to the top; caption `Size: <option>` · Select: `Red`, `Green`, `Blue`, a separator, a disabled `Purple`, `Blue` selected, beside a disabled select; caption `Color: <title>` · Pop-up menu: `Pop-up` opening `First`, `Second`, a separator, a disabled `Third`; caption `Answer: <title>` or `none` · Progress bar: 6 high · Tooltip: R48 |
| Collections | List: 1,000 rows `Row <n>`, 28 high, 240 high · Grid: 8 columns × 50 rows, 240 high (Now: grid-cell-editor R12: its cells edit, F2, a press of count 2 or typing opening an edit, Enter committing) · Scroll view: 20 labels `Line <n>`, 160 high |
| Icons & images | App icon: the demo's, 48 · Icon tile: the demo's, fill `dock.running`, which a click leaves as it is · Image: the stock `folder` icon and the demo's `controls` icon, 16 each (an icon exists at the one size its rasters were made at, so a request of another size shows nothing); a placeholder: the demo's `placeholder` icon (a picture frame), 48, beside a switch `Placeholder icon` (on) that shows it or clears it to nothing |
| Layout | Row · Column · Box (fill, border, radius, padding) · Separator (horizontal, and vertical between two labels) · Card layout: `Show Card Layout` opens a normal window titled `Card layout`, its content laid out by `CardLayout` (toolkit-parts R36): a text saying so and an `OK` button that closes it · Gap: rows of gap 0, 8, 16 · Align: start, center, end, stretch · Grow and shrink: a growing box beside a fixed one |
| Window parts | Toolbar and status bar: a bordered column 160 high of a toolbar (a button `Action` and a search field growing to the rest), then a status bar reading `Search: <text>` · Breadcrumb bar: `Home`, `Documents`, `Projects`, `Solibre`, `Notes`, most shown 4 · Menu bar: a line saying the app menu and `Edit` are its `Menu`s of `MenuItem`s · Tab view: tabs `First` and `Second`, 120 high · Sidebar: R32's switch and select |
| Windows & dialogs | Inspector: `Show Inspector`, the panel window of toolkit-parts' Demo window · Options window: `Show Options Window`, as there · Prompt dialog: `Show Dialog`, as there, caption `Answer: none` or `Delete` · Message dialog: `Show Message`, `The sample item was saved.` with `OK` · File chooser: `Open…` and `Save…`, captions `Opened: <path>` and `Save to: <folder>/<name>`, or `none` · About window: `Show About` |
| Behavior | Freeze: `Freeze for 10 seconds`, saying hover, scrolling and typing on this page go on while the app is frozen · Count: `Count`, caption `Clicks: <n>`, saying Super+Z undoes it and Super+Shift+Z redoes it · Reflow: the paragraph of toolkit-demo's Demo window, wrapping |

Now: canvas-slider R27 (Demo window, Controls): a `Slider` section after
`Select`.

Now: slider-follow-ups R20 (Demo window, Controls): the `Slider` section also
has upright sliders with a step and disabled, and sliders with tick marks.

Now: canvas-slider R28 (Demo window, Icons & images): a `Pointer area` section
after `Image`.

Now: basic-widgets R41 (Demo window): Controls' `Progress bar` section gains
bars with values, and a `Number field` section follows it; Layout gains `Group
box` and `Collapsible section` sections, and Windows & dialogs `Input dialog`
and `Progress dialog` sections, each last on its page.

### Reference cases

| Case | Draws |
| --- | --- |
| `demo <page>` | the window at 900 × 640, light, that page shown, one per page (eight) |
| `demo dark` | the Text page, dark |
| `demo compact` | the window at 640 × 640, compact, a tooltip shown |
| `demo compact pop-up` | the same, the Controls row's pop-up menu open |
| `demo narrow` | 360 × 480, hidden, the menu button; and with the overlay open |
| `demo search` | `Switch` searched |
| `demo nested` | Controls expanded, `Switch` selected, the page scrolled to it |
| `controls 2` | a checkbox off, on, mixed, hovered, focused and disabled; radio groups normal, focused and disabled; a select closed and its menu open with `Blue` checked |
| `split view` | a split view with the divider hovered |
| `tooltip` | a 320 × 160 window of a button with its tooltip shown below it, and `tooltip-edge`, a button at the window's bottom edge with its tooltip shown above it; the demo's own tooltip is in `demo compact`, and R48's `Hover me` is checked by a native test |
| `demo scale 2` | retaken at 900 × 640, with `demo-boxes.txt` rewritten |

`demo light`, `parts` and `parts narrow` go; `pop-up menu`, `about
window` and `destructive dialog` are retaken from the new pages. Every
reference case of Files and the Save and Open windows keeps an unchanged
look.

### Smoke test

Every boot 2 row of the demo keeps its sends' purpose and its checks,
acting on its widget on the page that holds it: a row first clicks that
page's row in the sidebar when another page is shown. `demo frozen`
stops the demo on Behavior for `Count`'s press, `not-responding` and
`frozen-marked`, then, for `frozen-typed` and `frozen-scrolled`, continues
it, selects the Text and then the Collections page, and stops it again
before typing and before scrolling. `demo-boxes.txt` gives each box with
its page. Every reference of the demo's window is retaken; so is every
reference showing a focus ring or a focused field, in any window, for the
orange focus color (`demo-focus`, `focus-click`, `focus-demo`,
`settings-dark-focused` and any other the design finds); and each other
reference the larger window or the new rows change, each named by the
design with its cause. New rows after `demo undo`:

| Label | Sends | Passes when |
| --- | --- | --- |
| `demo sidebar` | a click on the `Controls` row | `demo-controls` within 5 seconds |
| `demo search` | a click in the search field, `Switch`, Enter | `demo-search`: Controls shown at its Switch section, within 5 seconds |
| `demo overlay` | a resize to the minimum size; a click on the menu button; Escape | `demo-hidden`, `demo-overlay`, then `demo-closed` (the page again, with the focus ring back on the menu button), within 5 seconds each |

### Limits

| Limit | Value |
| --- | --- |
| Sidebar list rows | 512, titles 1 to 255 bytes of display text (a longer one shown ending in an ellipsis), 16 keywords of 1 to 64 bytes each |
| Split view widths | minimum and maximum 0 to 4,096 units, minimum not above maximum; a set width within them |
| Nesting | one level |
| Pages | 1 to 64 per page stack |
| Radio options | 2 to 16, texts 1 to 255 bytes |
| Select options | as a pop-up menu's items (toolkit-parts R24) |
| Checkbox text | 4,096 bytes |
| Tooltip text | 1 to 255 bytes of display text, or none to remove |
| Thresholds | 0 to 4,096 units, narrow below wide |

Each outside its range gives `kOutOfRange`, changing nothing.

### Edition layout

`applications/demo.app/icons/` gains `<name>-1x.pam` and `<name>-2x.pam`
(file 0644) for each of R26's icons, the eight pages', `about` and
`placeholder`; `icons/org.solibre.icons/` gains
the same for each stock icon of R27.

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor or
  limit lowered: the 80% gcovr branch floor over the toolkit, the
  file-chooser library and the display, and every C++ test program under
  AddressSanitizer and UndefinedBehaviorSanitizer. Mutation tests run only
  when the user runs `scripts/by-hand/run-mutation-tests.sh`.
- **Q2:** The audit's harnesses cover every message R25 and [App
  interface](#app-interface) add or change.
- **Q3:** Files and the Save and Open windows keep an unchanged look (R38),
  and every window not named in [Reference cases](#reference-cases) or
  [Smoke test](#smoke-test) too.
- **Q4:** `make smoke-test` passes under console-shell Q1's 420 seconds as
  desktop Q5 changed it, and every frame-time bar of earlier specs holds.
- **Q5:** A search edit or mode change of a sidebar of 512 rows shows in the
  same turn's commit; selecting a page shows it in the next frame after
  the app's turn.

## Constraints

- C++23 on musl, Clang 18, `-fno-exceptions`, no RTTI, errors as
  `std::expected`; no third-party library; vendor sources untouched.
- The toolkit's public API only, in apps and libraries; the toolkit names
  no library above it (ADR 0021); the file chooser stays a library (ADR
  0030); icons as ADRs 0002 and 0031 say; config as ADR 0029.
- gui.md holds: no Wayland or X11 path, no new library in the core or the
  helpers, and the worker's allow-list gains no call that opens a path.
- American spelling; "service", never server or daemon; each bundle's docs
  in its `docs/`; tests name `Covers: toolkit-showcase Rn`.

## Assumptions

- User decisions (2026-12-21), the brief's "Decided with the user": the
  sidebar in Files' style; the toolkit parts of R1, R9, R11 and R13; every
  navigation feature in the demo; the eight pages, headers, footer,
  nesting, search and coverage check; the layout rules; the three form
  controls; the page icons; 900 × 640; the file chooser's sidebar now,
  flat; no Color page.
- User decisions (2026-12-22): a sidebar's entries are "rows" (page row,
  child row, footer row), as AppKit and GTK say at the view level, so they
  don't clash with a menu's Item; the sidebar list is one Tab stop in Files
  and the Save and Open windows too (R4); a general tooltip any widget can
  have (R47), not one for the compact strip only; the worker moves the
  split view's divider (R9); R27's icons are stock icons; the `Sidebar
  mode` select (R32); the assumptions below stand.
- `SplitView`, `PageStack` and `StackSidebar` are common descriptive
  words with no vendor prefix, as `TabView` is, so they keep to ADR 0003.
- The 500 ms tooltip delay, the tooltip below its widget, and tooltips on
  disabled widgets follow macOS and GTK; a tooltip shows nothing on
  keyboard focus.
- The sidebar lists Icons & images fourth, under Widgets with pages 1 to 3,
  since the brief's headers group page 7 there; the page numbers are the
  brief's table's.
- The sidebar's selection and page switch wait for the app, as a tab
  view's do (toolkit-parts R70); checkboxes and radio groups flip at once,
  as switches do. Not chosen: a worker-side page switch, which would need
  the worker to hold the sidebar's rows and search.
  Now: controls-state-in-app-part-1 R1, R6: checkboxes and radio groups wait
  for the app too, as switches do.
- Auto mode's thresholds are 520 and 720 in the demo, so 900 × 640 shows
  the full sidebar, `demo resize`'s 700 units compact, and the minimum
  hidden.
- The brief's "Button roles" are shown as the destructive look a dialog's
  destructive role draws (toolkit-parts R38), since `Button` has no role.
- Menu/MenuItem are shown by the demo's own menus, which its Window parts
  page names; the demo gains no menu.
- The frozen smoke row is split across pages rather than the Behavior page
  holding copies of a field and a list, so every widget shows once.
- A mixed checkbox clicked becomes on; the user never makes it mixed.
- Rows start collapsed, and the page scrolled to a child's section doesn't
  move the selection when the user scrolls on.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-22 | R1, R34, Toolkit API | The sidebar list is its own class, `SidebarList`, not a `List` in sidebar style; R34 counts it when the demo's window holds one | The user's answer to the design's open question: its rows and calls share nothing with `List`'s |
| 2026-12-22 | R10 | While a stack sidebar is attached, its mode alone collapses the pane; the app's collapse and `SetSidebar` give `kNotPermitted` | Design review (architecture-reviewer 1): two owners of the pane's state |
| 2026-12-22 | R22, R23, R24, Interfaces, Icons & images, Controls | Choices draw no fill of their own: only the 16-unit mark box has a fill, in the control's white (`panel`), with a border always visible; a radio shows a dot in `accent` with white around it; focus rings use a new orange `focus` token round the mark; the two radio groups are top-aligned 32 apart; the Image section gains a toggled placeholder icon, and its icons ask for their rasters' size (16), not 32, which has no raster and showed nothing | Spike fix round 2 (user try-out): a box-wide fill showed on every choice and went solid blue when selected, hiding the label and the dot; the dark blue ring had no contrast; the image showed blank |
| 2026-12-22 | R12 | A wheel scrolls as toolkit-demo R38 says, the innermost scroller that can move, no longer "at its end scrolls nothing" | Spike review (spec-reviewer 8): R12 contradicted toolkit-demo R38, which every window keeps (Q3) |
| 2026-12-22 | R47, Limits | A tooltip is removed by setting none, not an empty text, which is now refused | Design review (project-docs-reviewer 1): ADR 0023 and toolkit-parts R37 |
| 2026-12-22 | Definitions (Unchanged look), Stock widgets, R45, Smoke test | The orange `focus` ring is system-wide: every control's focus ring and a focused field's border in every window take their color from the one `focus` token; focused references in any window are retaken, and toolkit-demo, system-settings, files-app and file-libraries gain Now lines | Spike review (spec-reviewer 14): the spike changed the ring everywhere while R38 and Q3 promised unchanged looks; the user chose system-wide, one color from one place |
| 2026-12-22 | Stock widgets | The theme gains the new tokens `focus` and `clear`; roles map to a token, not only an existing one | Spec review 5 (spec-reviewer 1): the text said every role maps to an existing token while adding two |
| 2026-12-22 | Stock widgets | A disabled selected radio option shows its dot and border in `disabled`; a disabled select draws as a disabled button does | Spec review 5 (spec-reviewer 2): the disabled radio's look was unstated though `controls 2` captures it |
| 2026-12-22 | R45 | Each spec whose Smoke test reference the design retakes for the focus color, such as text-editor's or spreadsheet's, gains a Now line | Spec review 5 (project-docs-reviewer 1): those specs' focused references could change with no Now line |
| 2026-12-22 | Demo window (Layout) | The card layout's button is `Show Card Layout`, opening a normal window titled `Card layout` laid out by `CardLayout`, not "a card window" | Spike review (spec-reviewer 20, project-docs-reviewer 5): no window kind is called card; the user asked what one is |
| 2026-12-22 | R26, Edition layout | The demo's bundle also gains `about` (the About footer row) and `placeholder` (the Image section) | Spike review (spec-reviewer 17): the spike's two icons had no requirement |
| 2026-12-23 | Stock widgets (Header) | The header's font role is `font.window.title` | Spike review (spec-reviewer 21): `window-title` is the font's name, not its role |
| 2026-12-23 | Smoke test | `demo overlay` ends on `demo-closed`, not `demo-hidden` again; after it the search is emptied and the Controls row collapsed; `demo resize` leaves the window 800 × 540 units; `demo keys` focuses Count with Tab then Shift+Tab; the references of the Now lines in toolkit-demo, toolkit-parts and desktop Smoke test are retaken: `demo-*`, `frozen-*` and `killed-hover` (the sidebar and the larger window), `focus-demo`, `app-menu`, `hung-menu` (the bar over the demo), `about-demo`, `about-solibre`, `dock-launched`, `system-menu`, `panel-*`, `dialog-above`, and Files', Text Editor's and Spreadsheet's that show the demo's window behind them | Build 5.7: the closed overlay's focus ring and the pointer differ from the hidden state before the click, so one name could not match both; the sidebar and the larger window change every reference showing the demo's window |
| 2026-12-23 | R38, Reference cases, Stock widgets | A sidebar list row whose icon cannot be read keeps the icon's place, empty, as Files' sidebar buttons do, so `desktop-scale-2` keeps its base reference | Fix round 1 (spec-reviewer 3): R38 and Q3 promise an unchanged look |
| 2026-12-23 | R38 | The windows also change their focus color, as Stock widgets says | Build 6.5: the spike's R38 said it, and the rebuild's had lost it |
| 2026-12-23 | R10 | Replacing the split view's content (`SetContent`) also gives `kNotPermitted` while a stack sidebar is attached, as it holds the page stack the sidebar watches | Fix round 1 (bug-reviewer 2): the replaced stack was freed under the sidebar |
| 2026-12-24 | Reference cases, R32 | The `tooltip` case is the toolkit's own 320 × 160 window, not the Controls page; the select is named by a `Sidebar mode` caption above it | Fix round 1 (spec-reviewer 1, 2): R48 is checked by a native test, and the case drew a synthetic window |
| 2026-12-24 | R41 | A `Now: adoption R2` line: the demo's Save and Open windows show the pinned folders and follow their changes | adoption R2, build batch 3, entry 2. |
| 2026-12-25 | R25, Stock widgets, Out of scope | `Now: toolkit-polish` lines: every item of a menu holding a checkable item keeps the check gutter and menu bar menus may have checked items; every disabled choice reads as disabled; a ring draws above the window's content and a grid with a selected cell draws none | toolkit-polish R41 (build batch 4, entry 4.3) |
| 2026-12-29 | R24 | A `Now: file-tracking R42` line: a `Select` holds any number of options | file-tracking entry 33 |
| 2026-12-25 | R41 | A `Now: app-framework R17, R29` line: both file libraries are public and the demo links both, over the file-chooser library's own chooser types | app-framework R26, build batch 3, entry 3. |
| 2026-12-30 | Demo window (Collections) | A `Now: grid-cell-editor R12` line: the Collections grid edits its cells | grid-cell-editor R14, build batch 5, entry 5.1 |
| 2026-12-31 | R12, Demo window | `Now: canvas-slider` lines: `ScrollView` scrolls both ways and keeps its center; the demo gains the `Slider` and `Pointer area` sections | canvas-slider R33, entry 7.7 |
| 2027-01-01 | Demo window | A `Now: slider-follow-ups R20` line: the `Slider` section's upright sliders and tick marks | slider-follow-ups R26 |
| 2027-01-01 | Definitions, R9, R22, R23, R39, App interface, Assumptions | `Now: controls-state-in-app-part-1` lines: the state of checkboxes, radio groups and dividers is the app's | controls-state-in-app-part-1 R23 |
| 2027-01-01 | Demo window (Controls, Layout, Windows & dialogs) | A `Now: basic-widgets R41` line: the demo shows the basic widgets' sections | basic-widgets R46 |
