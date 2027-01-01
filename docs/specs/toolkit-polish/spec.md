# Spec: toolkit-polish

## Summary

This task fixes the look and behavior faults found in the toolkit demo after
toolkit-showcase, and gives the status bar two styles. Any widget can now be
disabled, and its whole subtree draws and behaves as disabled. A label can
be linked to the control it names. Every disabled control, and its label,
draws in one shared disabled color. A grid with a selected cell draws no
focus ring. An app can turn any widget's focus ring off, and Text Editor
does for its typing area, whose caret shows focus. The stack sidebar's search field fills the sidebar. The status
bar gets a **full-width** style, the default, a row the app fills with
widgets of its choosing, which Files, Spreadsheet and Text Editor use, and
a **short** style holding one text. A bar has one of two fixed sizes,
small and large, as Apple's window bottom bars do. The text area reports its
caret, so Text Editor's bar shows the caret's line and column, and a View
menu item, checked while the bar is shown, shows or hides it. Menu bar
items can now show a check mark, drawn in a gutter left of the title that
every item of the menu keeps. App developers use the toolkit API,
and users see the results in the demo and the three apps. The brief is
`.vibes/ideas/toolkit-polish-vibe.md`. Its "Decided with the user" parts are
requirements here.

## Scope

**In scope:**

- Disabling a widget disables its subtree (R1 to R10).
- The shared disabled color, and disabled looks for choices and destructive
  buttons (R11 to R14).
- Linked labels (R15 to R20).
- One focus indicator: grids, and a general way for a widget to use its
  inner selection as its focus indicator (R21 to R24); a focus ring no
  other node covers (R52).
- Each widget's focus ring setting, and its use in Text Editor and the demo
  (R55 to R57).
- Each container's choice of rounded corners and bordered edges (R53).
- The stack sidebar's search field width (R25).
- Status bar styles and sizes, the full-width bar's widgets, messages and
  shown setting, and their use in Files, Spreadsheet and Text Editor (R26 to
  R36, R42, R43, R45).
- The text area's caret report (R44).
- Check marks on menu bar items, and the check gutter of every menu,
  pop-up menus included (R46 to R50).
- The demo's new examples (R37 to R40, R51, R54), and the documents the changes touch
  (R41).

**Out of scope:**

- A form-row widget built on linked labels, like SwiftUI's `LabeledContent`
  or Qt's `QFormLayout`. It comes in a later task.
- Range selection in the grid, and the range extent, Sum, Average and
  Count it would show in Spreadsheet's bar.
- Hover reporting for `Link`, such as a URL shown while the pointer rests on
  a link, and with it a status bar on the demo window itself.
- Inactive selection looks for `List` and `SidebarList`. Neither takes
  keyboard focus (`focus.cc:21-26`), so neither draws a ring next to its
  selection.
- Right-to-left mirroring of the status bar, and of a container's corners
  and edges (R53). Leading means left here.
- A different radius for each corner: a container's rounded corners share
  the radius `SetRadius` gives.
- Permanent bar widgets, which stay at the trailing edge while a message
  shows, as Qt's `QStatusBar::addPermanentWidget` adds. A later task may add
  them.
- Compact controls, such as a small `Button` or `Select` that fits a small
  bar.
- Remembering whether Text Editor's bar is shown between launches, which
  needs the config service.
- Changing a document's encoding or line endings from the bar.
- A mixed (dash) mark or a one-of-many bullet on menu items, as AppKit's
  mixed state and Qt's exclusive action groups give. An app marks
  one-of-many items with check marks itself.
- Icons on menu items other than the check mark.
- Delivering a node's disabled or checked state, or a labelled-by
  relation, to assistive tools. The screen-reader API comes in a later
  phase (`docs/architecture/gui.md:74-77`); this task puts them in the
  worker's scene tree for it (R5, R18, R50).
- Drawing focus rings only after keyboard navigation, hiding them after a
  click or typing, as CSS `:focus-visible`, GTK's `focus-visible` and Qt's
  `State_KeyboardFocusChange` do (source:
  research/focus-ring-on-text-areas.md). A later task may add it.

## Definitions

Glossary terms used here include Status bar, Linked label, Focus indicator,
Grid, Switch, Checkbox, Radio group, Select, Stack sidebar, Search field,
Dialog, Pop-up menu, Item and Checkable item.

- **Enabled in its window:** a widget is enabled in its window when it and
  every one of its ancestors are enabled. Otherwise it is **disabled**,
  whatever its own setting.
- **Own setting:** the enabled or disabled value the app last gave the widget
  itself. It is `enabled` unless the app sets it.
- **Shared disabled color:** the color the theme's new token `ink-disabled`
  gives in the current variant (R11).
- **Has focus:** a widget has focus when it is the focused node of the
  window that has the keyboard.
- **Bar widget:** a widget the app has added to a full-width status bar
  (R30).
- **Line (of a text area):** the text between two mandatory breaks the text
  area breaks its text at (LF, CR LF, CR, VT, FF, NEL, LS or PS,
  `text_layout.cc:42-60`), never a wrapped row. Lines are numbered from 1.
- **Caret:** the text area's insertion point; while there is a selection,
  the selection's end the user moved last.
- **Menu:** here, both a menu of the menu bar (`Menu`, its items
  `MenuItem`) and a pop-up menu (`PopUpMenu`, the menu a `Select` opens
  included).
- **Check gutter:** the room before every item's title that holds a
  checked item's mark (R48, R49).

## Requirements

### Disabled through the tree

- **R1:** Every widget, containers included, has an own setting, which the
  app sets with `SetEnabled(bool)`. The setters the controls have today keep
  working as they do.
- **R2:** A widget disabled through an ancestor draws and behaves exactly as
  if its own setting were disabled. It draws its disabled look and no hover
  or pressed look. The user's pointer and keys get no focus, no edits, no
  clicks, picks or selection changes from it, and none of its callbacks fire
  from them. Tab skips it, and it never takes the first focus. This includes
  the grid's first-focus rule (spreadsheet R34). Two things stay, as for a
  control disabled itself: a disabled text area, scroll view or list still
  scrolls by the wheel and its scroll bar (text-editor R4), and a disabled
  widget still shows its tooltip (toolkit-showcase R47). The app's own
  setter calls, such as `SetOn` or `SetText`, still work.
- **R3:** When the widget that has focus becomes disabled through an
  ancestor, the focus moves as it does today when a focused control is
  disabled itself.
- **R4:** Enabling an ancestor again gives each descendant back its own
  setting. A checkbox the app disabled itself stays disabled when its
  disabled container is enabled.
- **R5:** In the worker's scene tree, a node disabled through an ancestor
  has the same disabled state as a control disabled itself, the one state
  the later screen-reader API will read.
- **R6:** A disabled `Label` draws its text in the shared disabled color,
  whatever color the app gave it: `text.body`, `text.secondary`,
  `text.title`, another role, a token or `#rrggbb`. Its font does not
  change.
- **R7:** A `Label` that is enabled in its window, and is unlinked or linked
  to a control that is enabled in its window, draws as it does today and
  never dims.
- **R8:** A disabled `Switch` draws its text in the shared disabled color.
  Its track and knob draw as today's disabled switch does.
  Now: toolkit-polish-2 R7, R8: the disabled tracks have colors of their
  own, `accent-disabled` (on) and `line-disabled` (off).
- **R9:** A disabled `Checkbox` draws its text in the shared disabled color.
  So does each option of a disabled `RadioGroup`.
- **R10:** A widget with no disabled look of its own draws unchanged when it
  is disabled. Such widgets include `Image`, `AppIcon`, `Separator`,
  `ProgressBar`, and the fill and border a container is given. A disabled
  `TextField` or `TextArea`, which has a disabled fill, dims its text too
  (`text.body.disabled`).
  Now: basic-widgets R4: a disabled progress bar's percentage label dims as a
  `Label` does; its track and bar still draw unchanged.

### Shared disabled color and disabled looks

- **R11:** In both variants, these parts are drawn in the shared disabled
  color: a disabled label (R6), a Switch's or choice's text (R8, R9), the
  border of a disabled choice, the fill of a disabled on or mixed checkbox,
  the dot of a disabled on radio option, and the text of a disabled `Link`,
  which drew in `text.secondary` before (toolkit-parts' Link look). No part
  gets a disabled color of its own.
  `ink-disabled` is a new token, dark enough to read as label text:
  `#8a93a3` light, 3.1 : 1 against `panel` `#ffffff`, and `#6b7386` dark,
  3.3 : 1 against `panel` `#20242d`. If Q2's look in QEMU finds it too
  faint, that one token is darkened, and this line with it.
  The `disabled` token keeps its value (`#cfd5e0` light, `#2c3340` dark),
  so the fills that stay light keep it: `button.fill.disabled`,
  `button.destructive.fill.disabled` and the switch tracks.
  Now: toolkit-polish-2 R7, R8, R10: the switch tracks no longer use
  `disabled`, and the dark `disabled` is `#3a4150`.
- **R12:** Every disabled choice reads as disabled. The cases are:
  - **An off checkbox or an off radio option:** its border is in the shared
    disabled color, with no fill (`clear`).
  - **An on or mixed checkbox:** fill and border are in the shared disabled
    color, with its `✓` or dash in `choice.mark.disabled`.
  - **An on radio option:** drawn as today, its dot and border in the shared
    disabled color.

  This replaces toolkit-showcase's "Disabled choices draw no fill … and keep
  their border" (`docs/specs/toolkit-showcase/spec.md:438-441`).
- **R13:** A disabled `Select` draws as a disabled button does, as today.
- **R14:** A disabled `Button` whose fill is `button.destructive.fill` draws
  exactly as the demo's disabled `Disabled` button does: fill
  `button.fill.disabled`, text `button.text.disabled`. Dialog's destructive
  buttons use the same fill, so they get the same disabled look.

### Linked labels

- **R15:** `Label::SetFor(control)` links the label to `control`, replacing
  any earlier link of that label. `Label::ClearFor()` ends the link. A label
  links to at most one widget, and a widget can have several linked labels.
  `SetFor` on the label itself or on any other `Label` gives
  `Error::kOutOfRange` and changes nothing, so a label is never linked to a
  label.
- **R16:** A linked label is disabled (R6) while its control is disabled,
  whether the control is disabled itself or through an ancestor. A linked
  label is also disabled through its own ancestors (R2).
- **R17:** A click on a linked label works only while the label and its
  control are both enabled in their window. A click is a press and a release
  on the label. Its effect depends on the control:
  - **A control that takes focus:** the click focuses it, as a click on the
    control would.
  - **A `Checkbox` or a `Switch`:** the click also flips it, exactly as a
    click on the control does, and calls `OnToggled` or `OnFlipped`.
  - **A `RadioGroup`:** the click focuses the group and leaves its selection
    as it is.
  - **A control that takes no focus, or a disabled control:** the click does
    nothing.
- **R18:** A linked control's accessible name is its label's text. With
  several linked labels, it is their texts joined by one space, in the
  order the labels were linked. The name the app gives with `SetLabel`
  takes precedence over linked labels, as HTML's `aria-label` does over
  `<label for>`. The worker's scene tree holds each linked label's link to
  its control, from which the later screen-reader API gives the
  labelled-by relation.
- **R19:** If the control is destroyed before its label, the link ends and
  the label becomes plain, as if `ClearFor()` had been called. If the
  label is destroyed or unlinked first, the control's accessible name goes
  back to what it would be without that label.
- **R20:** A link has no effect (R16 to R18) while the label and its control
  are not in the same window. It takes effect once they are in the same
  window.

### One focus indicator

- **R21:** A grid with at least one row and one column always has a selected
  cell, and its selected cell's outline is its focus indicator. While the
  grid has focus, the outline is drawn in `grid.selection`, as today, and the
  grid draws no focus ring.
  Now: grid-cell-editor R7: the outline stays while a cell editor is open over
  the cell, in `grid.selection` while the cell editor has the focus.
  Now: grid-editor-follow-ups R18: while the cell editor is open the outline
  goes around the whole grown editor, not only its cell.
- **R22:** While a grid with a selected cell does not have focus, the cell's
  outline is drawn in the new role `grid.selection.inactive`.
  Now: grid-cell-editor R7: the outline is also in `grid.selection.inactive`
  while the linked field has the focus, and while the window isn't active.
- **R23:** A focused `grid` node with no rows or no columns, such as one a
  client sends over the app interface, draws the focus ring, as today.
  `Grid::SetSize` refuses such a size, so this is tested at the display
  worker.
- **R24:** A screen never shows more than one focus indicator that looks
  active. Any node can use its inner selection as its focus indicator in
  place of the ring. The display draws this from a node property, not from
  a check of a widget kind (ADR 0032). The toolkit sets the property for
  `Grid`; it has no public toolkit call.

- **R52:** A focus ring is never covered by another node of its window's
  content. It draws above every other node of that content, so a later
  sibling, such as a full-width status bar below a focused text area, hides
  none of it. A tooltip and an overlaid node with its children, such as the
  short status bar (R27), still draw above the ring. Only an ancestor
  that clips its children, such as a scroll view, clips the ring, as it
  clips the focused node. No widget gets a fill to cover a ring.

### Focus ring setting

AppKit's `focusRingType = .none` and WinUI's `UseSystemFocusVisuals =
false` give each control this choice; neither platform turns a text area's
ring off for the app (source: research/focus-ring-on-text-areas.md).

- **R55:** Every widget has a focus ring setting, on unless the app turns it
  off with `SetFocusRing(false)`; `SetFocusRing(true)` turns it on again.
  While it is off, the widget draws no focus ring while it has focus, and
  nothing else about it changes: it takes focus by Tab, click and linked
  label as before, behaves and draws as before, and its node in the
  worker's scene tree holds the same role, name and states. While it is
  on, the widget's ring is as R21 to R24 and R52 say, text fields and text
  areas included. The setting covers every place the widget's own focus
  lands, such as a `RadioGroup`'s options, a `TabView`'s tabs, a
  `BreadcrumbBar`'s segments or a `SplitView`'s divider, those it adds
  later included, and never a widget the app put inside it, such as a tab's
  page or a split view's pane. A container's setting changes none of its
  descendants', and on a widget that never takes focus it changes nothing.
  It never changes an indicator a widget draws itself,
  such as a text area's caret or a grid's selected cell outline (R21,
  R22). The app chooses where to turn a ring off, and answers for focus
  still showing there; a caret counts as a focus indicator (WCAG 2.4.7,
  source: research/focus-ring-on-text-areas.md).
- **R56:** Text Editor's document text area has its focus ring off; its
  caret shows focus, as WCAG 2.4.13 allows for a large editing region such
  as a word processor's or code editor's (source:
  research/focus-ring-on-text-areas.md). Every other widget of Text Editor
  keeps its ring.

### Container corners and edges

- **R53:** Every container (`Column`, `Row`, `Box`) chooses which of its
  four corners are rounded, each on or off independently of the others,
  and which of its four edges its border is drawn on, each independently.
  Both are all four unless the app sets them, so a container draws as
  today until then. A rounded corner takes the radius `SetRadius` gives;
  a corner that is off is square, its fill and border included. An edge
  that is off has no border, and the border's width is unchanged on the
  others. The border follows a rounded corner's curve only when both edges
  that meet there are on; with one on, that edge's line ends where the
  curve begins. A focus ring around a container is rounded, at its radius
  plus 2, only at the corners that are rounded, and square at the others.
  Corners are named top-left, top-right, bottom-right and
  bottom-left, and edges top, right, bottom and left, as `SetPadding`
  names its sides; they never mirror (Scope). The short status bar uses
  these settings for its look (Interfaces).

### Sidebar search

- **R25:** In full mode, a stack sidebar's search field fills the width
  between the sidebar's padding at every sidebar width. It follows the
  divider as the user drags it. In compact mode, search stays an icon, as
  today.

### Status bar styles

- **R26:** A `StatusBar` has one of two styles, short or full-width. The
  full-width style, at the small size (R45), is the default. The app chooses the style when it makes the
  bar, and it is fixed for the bar's life.
- **R27:** A short bar sizes to its text and ends it in an ellipsis beyond
  its maximum width. Its maximum width is half the width of the widget it is
  placed in. It is drawn over that widget's content at its bottom leading
  corner, and it takes no room in the layout. It takes no focus, and a click
  on it does nothing. The Interfaces section gives its look.
- **R28:** A short bar is hidden while it has neither text nor a message,
  or while its shown setting (R42) is off, and is shown again as soon as it
  has either and the setting is on.
- **R29:** A full-width bar spans the whole width at the bottom of the
  widget it ends, as today's bar does, whatever its parent's alignment of
  its children and whatever the bar holds, with its edge line on.
  `SetEdgeLine(false)` removes the edge line.
- **R30:** A full-width bar is a row the app fills with any widgets it
  chooses, as it fills a `Toolbar`: it adds, inserts, removes and clears bar
  widgets with the calls `Toolbar` has. Its layout is a toolbar's: padding
  0 8, a gap of 8, bar widgets placed from the leading edge in order and
  centered across, and any of them able to take the free width with
  `SetGrow`. To center something, the app gives a growing `Label` centered
  alignment; to place something at the trailing edge, it puts a growing
  widget before it. The bar draws nothing between bar widgets: an app wanting
  a line adds a vertical `Separator`. Its height is its size (R45), whatever
  it holds. A bar widget taller than the bar is centered across and clipped
  to the bar, never refused. A short bar holds no widgets: adding or inserting one
  gives `Error::kOutOfRange` and changes nothing.
- **R31:** A full-width bar is shown while its shown setting (R42) is on,
  whatever it holds. It never hides by itself.
- **R32:** Messages work as toolkit-parts R20 says. On a full-width bar, a
  message hides every bar widget and is drawn in their place, aligned
  leading, in the short bar's text font and color, as Qt's
  `QStatusBar::showMessage` hides the widgets added with `addWidget`. The bar
  widgets come back when the message ends. A message is one line, and one
  wider than the bar's width less its padding ends in an ellipsis. The bar
  never grows for it.
- **R33:** A short bar's text, and a message on either style, follow
  `SetText`'s rule of today, at most 4,096 bytes. A longer text gives the
  error that `SetText` gives today. `SetText` on a full-width bar gives
  `Error::kOutOfRange` and changes nothing: the app shows text with a
  `Label` it adds. `SetEdgeLine`, `true` or `false`, on a short bar gives
  `Error::kOutOfRange` and changes nothing: a short bar's border is fixed
  (Interfaces).
- **R42:** Every `StatusBar` has a shown setting, on unless the app turns it
  off. While it is off the bar is not drawn and takes no room, and its bar
  widgets take no input. Turning it on again shows the bar as it was, with
  any message still running.
- **R45:** A full-width bar has one of two fixed sizes, small (22 units high)
  and large (32), as Apple's window bottom bars have. A short bar is always
  small, and only the full-width style takes a size, so a short bar can't be
  made large. The app picks the size when it makes the bar, small by
  default, fixed for the bar's life. A bar's text and messages are in
  `font.body`, which fits the small size.

### The apps' status bars

Each app's bar below is full-width and small, with its edge line, as
Finder's is.

- **R34:** Files' bar holds one growing `Label` with centered alignment,
  showing its files-app R26 text, the selected entry's part included,
  centered as today. Its messages work as R32 says.
- **R35:** Spreadsheet's document window ends in a bar below the grid. It
  holds one `Label` at the leading edge showing the selected cell's address,
  such as `B7`, following every selection move. The toolbar's address box
  stays, as spreadsheet R18 says.
- **R36:** Text Editor's bar holds, in order:
  1. a `Label` `Ln <line>, Col <column>` of the caret, such as `Ln 4, Col 12`;
  2. a `Label` `<n> lines` of the document's line count, `1 line` for one;
  3. a `Label` `<n> selected` of the selection's length while there is a
     selection, such as `12 selected`, and an empty text while there is
     none;
  4. a growing empty `Label`; and
  5. a `Label` `UTF-8 · <ending>`, its ending as adoption R14 says.

  The first three follow every caret report and edit (R44). Numbers are
  written in digits with no grouping, such as `12000 lines`.
- **R43:** Text Editor gains a `View` menu after `Edit`, holding one
  checkable item, `Status Bar`, checked while its bars are shown (R46).
  Picking it turns the shown setting (R42) of every open document window's
  bar off or on, and its mark with it, and windows opened later in the run
  follow. Each launch starts with the bars shown and the item checked.

### Text area caret

- **R44:** A `TextArea` gives the caret's line and column, the selection's
  length, and its text's line count, and calls a handler the app sets after
  each change of any of them, whether from the user's keys or pointer, an
  edit or `SetText`. The handler runs on the event loop's thread, with the
  values as of the change. Changes the worker makes within one frame may
  come as one call with the latest values. Before the first report the
  values are line 1, column 1, nothing selected and the line count of
  `Text()`. The units:
  - **Column:** 1 plus the code points before the caret on its line, a tab
    counting one.
  - **Selection length:** the code points selected, each line break
    counting one (a CR LF counts one).
  - **Line count:** the number of line breaks plus 1, so a final line
    ending starts an empty last line that counts, and an empty text has 1
    line. The caret's line is never greater than the count.

### Menu check marks

The app owns each mark, as AppKit's `NSMenuItem.state` is the app's to set;
Qt's checkable `QAction` and WinUI's `ToggleMenuFlyoutItem` flip
themselves, which lets a mark disagree with the state it shows. The mark is
on the leading side, as on all four of macOS, GTK, Qt and WinUI. The gutter
is kept on every item of a menu holding any checkable item, as Qt's Fusion
style and WinUI's `MenuFlyout` keep it; AppKit keeps it on every menu, and
GTK on every item of a section with a toggle item. A menu with no checkable
item keeps today's look.

- **R46:** `MenuItem` gains `SetChecked(bool)` and `IsChecked()`. The first
  `SetChecked` call, `true` or `false`, makes the item checkable for the
  rest of its life. `IsChecked()` is `false` for an item never checked.
  Picking an item, by the pointer or its shortcut, never changes its mark:
  the app sets it, usually from `OnPicked`. The mark shows the next time the
  menu is drawn, and at once in an open menu.
- **R47:** `PopUpMenu::SetChecked(index, checked)` makes its item checkable
  in the same way, and otherwise works as today. `Select` and the stack
  sidebar's menu, which already mark an item with it, need no change of
  their own.
- **R48:** In a menu holding at least one checkable item, every item keeps
  the check gutter, whether it is checked, unchecked or not checkable, so
  no title moves when a mark is set or cleared, even when none is checked.
  A menu with no checkable item has no gutter and draws as today.
  Separators span the menu as today. This replaces toolkit-showcase R25's
  rule that the column is drawn only while an item is checked.
- **R49:** A checked item draws `✓` (U+2713, the mark `Checkbox` draws) in
  its check gutter, left of its title, in its title's color in each state:
  `menu.text`, `menu.text.hover` while hovered, and `menu.text.disabled`
  while disabled. The Interfaces section gives the gutter's size.
- **R50:** In the worker's scene tree, a checkable item's node has the role
  `menu-item-checkbox` and carries its checked or unchecked state, following
  each change. An item that is not checkable keeps the role `menu-item` and
  has no such state.

### Demo

Each new example follows toolkit-showcase's layout rules. Variants of one
widget share a line.

- **R37:** On the Controls page, the Button section's second line holds
  `Delete` and a disabled `Delete`, both with `button.destructive.fill`.
- **R38:** The Checkbox section's first line holds `Checkbox`, a disabled
  off `Disabled`, and a disabled on `Disabled on`.
- **R39:** The Behavior page gains two sections after Reflow:
  - **Linked label:** a line holding a label `Name` linked to a text field
    with the placeholder `Your name`, and on the line below it a switch
    `Field enabled`, on at first. Turning the switch off disables the field, and the label dims
    with it.
  - **Disabled container:** a switch `Group enabled`, off at first, above a
    column bordered in `field.border` with padding 12. The column holds a
    label `Shipping`, a checkbox `Gift wrap`, a radio group `Standard`,
    `Express`, a text field with the placeholder `Postcode` and a button
    `Apply`. All of them dim and take no input while the switch is off.
- **R40:** On the Window parts page, the section `Toolbar and status bar`
  becomes two sections:
  - **`Toolbar and short status bar`:** today's 160-high
    framed sample, with a short bar showing `Search: <text>`, and `No
    search` while the search is empty, so the bar is always seen at the
    frame's bottom leading corner. The sample no longer calls
    `SetEdgeLine` (R33).
  - **`Full-width status bar (the default)`:** a 160-high framed sample ending in a
    small full-width bar holding, in order, a label `Leading`, a growing
    label `Center` with centered alignment, a vertical separator, and a link
    `Show message`. A click on the link shows the message `Saved` for 3
    seconds (R32). Beside it, a second such sample ends in a large bar
    holding a label `Large`.
- **R51:** The demo gains a `View` menu after `Edit`, holding a checkable
  item `Check Mark`, checked at first, whose picking flips its mark, then a
  plain item `Plain Item`, whose picking does nothing, which shows the kept
  gutter. The Window parts page's Menu bar section reads `The app menu,
  Edit and View above are Menus of MenuItems. Pick View's Check Mark to
  set or clear its mark.`

- **R54:** On the Layout page, a section `Corners and edges` follows Box.
  Its line holds three swatches as the Box section's, each with radius 12:
  `Top corners`, with only its top-left and top-right corners rounded;
  `One corner`, with only its top-right corner rounded; and `Top and
  right`, with its border on its top and right edges only and its
  top-right corner rounded, as the short status bar has.

- **R57:** On the Text page, the Text area section's line holds two text
  areas side by side, each 120 high and taking an equal share of the
  line's width: today's, and one with its focus ring off (R55)
  holding `This area draws no focus ring.` and `Its caret shows focus.` on
  two lines. Below the line, a caption reads `Focus each area: the first
  draws a focus ring, the second only its caret.`

### Documents

- **R41:** These documents are brought into line with this spec:
  - `docs/specs/toolkit-showcase/spec.md`: the disabled looks (430-446),
    the focus rings, R25's check column (R46 to R48), and the out-of-scope
    line on checked menu bar items (41).
  - `docs/specs/toolkit-parts/spec.md`: R20, the API table (727), the
    status bar look (747), the Link's disabled look (753, R11), and the
    out-of-scope line (39).
  - `docs/architecture/gui.md`: "checked items in the menu bar's menus"
    comes off the Deferred list (412), and the interface versions (234)
    become the new ones.
  - `docs/specs/toolkit-demo/spec.md` Accessibility roles: also
    `menu-item-checkbox`, and a control's label is its linked labels'
    texts (R18, R50).
  - `docs/specs/toolkit-demo/spec.md` R24: a focused control's ring
    (`Now: toolkit-polish R21, R53, R55`).
  - `docs/specs/scene-workers/spec.md` R6: a full connection also keeps the
    newest `area-caret` of each text area (`Now: toolkit-polish R44`).
  - `docs/specs/files-app/spec.md` R26.
  - `docs/specs/adoption/spec.md` R14: its "no edge line" and its bar's
    contents (R36).
  - `docs/specs/text-editor/spec.md`: the View menu (R43), and R4: the
    document text area's focus ring (`Now: toolkit-polish R56`).
  - `docs/specs/spreadsheet/spec.md`: the status bar is in scope now.
  - The role tables in the toolkit's and the display service's
    `docs/reference.md`, their `MenuItem`, `PopUpMenu` and `menu-item` rows,
    and the toolkit's how-to for status bars, linked labels and check marks.
  - `src/services/org.solibre.desktop/docs/reference.md`: menu bar menus
    may have checked items, and the check gutter (R48).
  - `src/applications/org.solibre.files/docs/reference.md`: the status bar
    row's height (R45).
  - `src/applications/org.solibre.text-editor/docs/reference.md`: the bar's
    contents (R36), the View menu (R43) and the text area's focus ring
    (R56).
  - `src/applications/org.solibre.demo/docs/reference.md`: the Window parts
    row (R40, R51), the Behavior page's new sections (R39), the Layout
    page's new section (R54), the Text page's text areas (R57) and the View
    menu (R51).
  - The toolkit's `Container` reference row and its how-to: corners and
    edges (R53).
  - The toolkit's `Widget` reference row and its how-to: the focus ring
    setting, and when to turn it off (R55).

  Each change follows the project's `Now: toolkit-polish R<n>` convention.

## Interfaces

### Toolkit API

| Class | Calls |
| --- | --- |
| `Widget` | `SetEnabled(bool)` (the own setting); whether it is enabled itself, and whether it is enabled in its window (R1 to R4); `SetFocusRing(bool)` and whether the setting is on (R55) |
| `Label` | `SetFor(Widget&)`, `ClearFor()` (R15) |
| `Container` | `SetCorners(Corners)` and `SetBorderEdges(Edges)`, each a value of four on-or-off flags, all on by default (R53) |
| `StatusBar` | a style value given to the constructor, `StatusBarStyle::FullWidth()` small by default (R26): `StatusBarStyle::Short()`, or `StatusBarStyle::FullWidth(size)` with size small or large, an enum, small by default, so only the full-width style takes a size (R45); `Add`, `Insert`, `Remove` and `Clear` as `Toolbar`'s, for a full-width bar (R30); the shown setting and whether it is on (R42); `SetText` and `SetEdgeLine` (R33), `ShowMessage` and `ClearMessage` as today |
| `TextArea` | the caret's line and column, the selection's length, the line count, and a handler for their changes (R44) |
| `MenuItem` | `SetChecked(bool)`, `IsChecked()` (R46) |
| `PopUpMenu<T>` | `SetChecked(index, checked)` as today, now making the item checkable (R47) |

The design gives the exact names. toolkit-parts R37 (optionals) and ADR
0023 apply to each.

### Theme roles

The new token `ink-disabled` has a value in each variant (R11). Each new
role, and the one changed role, maps to a token in both variants:

| Role | Token |
| --- | --- |
| `text.body.disabled`, `text.secondary.disabled`, `text.title.disabled` | `ink-disabled` |
| `choice.border.disabled` | `ink-disabled` |
| `link.text.disabled`, `link.visited.disabled` | `ink-disabled` |
| `choice.fill.on.disabled` (changed from `disabled`) | `ink-disabled` |
| `button.destructive.fill.disabled` | `disabled` |
| `button.destructive.text.disabled` | `ink-soft` |
| `grid.selection.inactive` | `ink-soft` |

`drawing/roles.h` lists each role.

### Status bar looks

| Style | Look |
| --- | --- |
| Short | small, 22 high (R45), padding 0 8, text in `font.body` and `text.secondary`, one line; fill `panel`; a 1-unit `line` border on its top and trailing edges; radius 6 at its top trailing corner, square elsewhere, each through R53's settings |
| Full-width | 22 high when small, 32 when large (R45); a row with padding 0 8 and a gap of 8 (R30); no fill of its own; a message in `font.body` and `text.secondary`, one line; its edge line a horizontal `Separator` along its top, in the role `separator` (token `line`) as every separator, never an accent or focus color |

### Menu check gutter

The check gutter is a 16-unit column for the mark, then the item's 16-unit
gap, before the title, inside the item's padding of 12, as today's pop-up
check column (toolkit-showcase R25). The mark is centered in its column, in
the title's font. No new role is added (R49).

### Accessibility

What the worker's scene tree holds for the later screen-reader API is each
node's role and accessible name: a linked control's name (R18) and a
checkable item's role (R50). It also holds each label's link (R18), each
node's disabled state (R5) and each checkable item's checked state (R50).

### App interface

Each interface whose messages change goes up one version, its changes made
in place: the earlier version's messages are not kept, so each interface
accepts only its new version, as today's do. At least these change:
a node's enabled state passed down the tree, the inner-selection focus
property, a node's focus ring setting (R55), the label link, the status bar's overlay placement, a
container's border on chosen edges and radius on chosen corners (R53), the text
area's caret report, the new roles, and a menu bar item's checkable and
checked state, which today's rule refusing a checked item outside a pop-up
menu no longer refuses. The menu bar's menus are drawn by the desktop from
the items its `menu` windows carry (ADR 0027), so the display core's menu
message to the desktop carries each item's checkable and checked state too.

## Quality requirements

- **Q1:** Render tests pin each look in the light and dark variants: R6, R8,
  R9, R11 to R14, R21 to R23, R25, R27, R29 to R32, R36, R42, R45, R48,
  R49, R52, R53 and R55. R52's include a tooltip and the short bar each drawn
  over a ring. R55's include a focused text area and a focused grid, each
  with its ring off. Each test names its ids.
- **Q2:** After `make run`, every behavior of R1 to R57 works in QEMU under
  the host's mouse and keyboard.

## Constraints

- C++ in the toolkit (`src/libraries/org.solibre.toolkit/`), the display
  service (`src/services/org.solibre.display/`: its core, worker, scene and
  drawing code and its theme `themes/solibre.kdl`), the desktop
  (`src/services/org.solibre.desktop/`), which draws the menu bar's menus,
  and the apps Files, Spreadsheet, Text Editor and the demo.
- ADR 0021: the status bar's styles and the linked label live in the
  toolkit, not in apps. ADR 0032: new looks compose from generic node
  properties.
- American spelling in all new text.
- The brief's file and line references are to master at dbc99986. The
  app-framework task changes the windows of Files, Text Editor and
  Spreadsheet, so they must be checked again against the base this task is
  built on.

## Assumptions

- **Disabled labels:** a disabled label dims whatever its color (R6). The
  brief says everything in a disabled container draws as disabled, and a
  hex color has no `.disabled` variant.
- **Buttons:** a disabled button keeps today's `button.text.disabled`
  (`ink-soft`) on `button.fill.disabled`. The brief's "label shares its
  disabled color" applies to the separate texts of Switch, Checkbox and
  radio options. A button's own text is not a separate label.
- **Custom button fills:** a fill the app gives other than
  `button.destructive.fill` dims only if its role has a `.disabled` variant,
  as `ResolveColor` does today.
- **Short bar size:** the short bar's maximum of half its container's width
  and its look follow Safari's status overlay and today's bar.
- **Bar sizes:** small and large are 22 and 32 units, the user's "same 2
  fixed sizes" as Apple's. `font.body` is 16 units (`solibre.kdl:87`), so
  its line fits 22; today's 24-unit bars become 2 units shorter. A `Button`,
  `Select` or text field is 36 high and a `Switch` 24 (`looks.cc:20,43`), so
  none fits a small bar whole (R30); labels, links, separators and 16-unit
  images do, and the three apps and the demo put only these in their bars.
- **Spreadsheet selection:** Spreadsheet always has one selected cell
  (`grid_view.cc:180`), so an address in its bar is never empty.
- **Demo texts:** the demo examples' texts and their place on the Behavior
  page are this spec's choice, and match the demo's existing texts in
  style.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-24 | R44 | Column and selection length count code points, not grapheme clusters; a tab and a CR LF still count one | design-1 project-docs-reviewer 1: a cluster count of a long line or a large selection, such as Super+A on 128 MiB, scans it, against text-editor R45; code points and Line breaks are summed in the rope's nodes, so each value costs the text's logarithm |
| 2026-12-24 | Toolkit API (`StatusBar`) | The style is a `StatusBarStyle` value, `Short()` or `FullWidth(size)`, not two enums | design-1 architecture-reviewer 5: a short bar then can't be given a size |
| 2026-12-24 | App interface | Spike: an interface's version rises with its added fields in place; the earlier version's messages are not kept as a separate set, so `kMinVersion` equals `kMaxVersion` as before | the generator keeps one set of messages per interface; keeping two would be a generator change this task does not need |
| 2026-12-24 | App interface (`label-for`) | Spike: a `label-for` that names a missing node or a text control is not a commit-time protocol error; the worker resolves it at frame time and a label with no control draws as any label | the toolkit never sends one, so the worker's tolerant read is the simpler rule |
| 2026-12-24 | R44 | Spike: the worker reports after each event and each commit that changes a caret, not strictly once per frame | a frame timer would add a second path; R44's "may come as one call" allows either |
| 2026-12-24 | App interface | The paragraph now says versions rise in place, matching the row above; the spike rows are retagged from R47 and R15 to App interface | spike-1 spec-reviewer 4 and 14, architecture-reviewer 1, project-docs-reviewer 4 |
| 2026-12-24 | R5, R18, R50, Out of scope, Accessibility | Restated as what the worker's scene tree holds (the disabled state, the label's link, the checked state and role); delivering them to assistive tools is out of scope until the screen-reader API | spike-1 spec-reviewer 9, architecture-reviewer 3, bug-reviewer 6: the project has no screen-reader API yet (`docs/architecture/gui.md:74-77`), so the old wording could not be tested |
| 2026-12-24 | R11 | `ink-disabled`'s values and contrast stated; "set in QEMU during the spike" becomes Q2's look, darkening the token if too faint | spike-1 spec-reviewer 8 |
| 2026-12-24 | Theme roles | `link.text.disabled` and `link.visited.disabled` added, both `ink-disabled` | spike-1 spec-reviewer 10: R11's Link text needs them |
| 2026-12-24 | App interface | A container's border on chosen edges and radius on chosen corners added | spike-1 spec-reviewer 7: the short bar's look (top and trailing border, top trailing radius) can't be drawn with today's `container` |
| 2026-12-24 | R29, Status bar looks | A full-width bar spans its parent's width whatever the parent's alignment; its edge line is named as role `separator` (token `line`) | spike-1 spec-reviewer 6, user-1, user-3: the spike's bars stopped at their content's width, and Text Editor's edge line drew reddish |
| 2026-12-24 | R39 | The switch `Field enabled` is on the line below the linked label | spike-1 spec-reviewer 16 |
| 2026-12-24 | R40 | The short bar sample shows `No search` while the search is empty | spike-1 user-2: the sample hid at first, so it was never seen |
| 2026-12-24 | R5, R18, R50 | The user accepted the restatement above | the user's answer, 2026-12-24 |
| 2026-12-24 | R53, Toolkit API (`Container`), App interface, Status bar looks, Scope | Every container chooses its rounded corners and bordered edges, each independently, through public calls; the short bar's look uses them; one radius for all rounded corners; no mirroring | spike-1 spec-reviewer 7 and the user's answer, 2026-12-24: corners are each container's configuration, not a special container's |
| 2026-12-24 | R54, R41, Q2 | The Layout page shows chosen corners and edges | the user's answer, 2026-12-24 |
| 2026-12-24 | R52, Q1 | A focus ring draws above every other node of its window; only a clipping ancestor clips it | spike-1 user-4: Text Editor's reddish line was the text area's ring, 2 units outside its box, covered in part by the later status bar |
| 2026-12-24 | R52, Q1 | The ring draws above its window's content but below a tooltip and an overlaid node such as the short bar; Q1 tests both | spec-4 spec-reviewer 1: the ring would otherwise paint over the worker's tooltip and the short bar |
| 2026-12-24 | Accessibility | Restated as what the scene tree holds for the later screen-reader API, not what reaches assistive tools today | spec-4 spec-reviewer 2: delivery is out of scope |
| 2026-12-24 | R53 | A border follows a rounded corner's curve only when both its edges are on; otherwise the on edge's line ends where the curve begins | spec-4 spec-reviewer 3: Q1's render tests need one answer |
| 2026-12-24 | R55, R56, R57, Summary, Scope, R41, Toolkit API (`Widget`), App interface, Q1, Q2 | Every widget has a focus ring setting, on by default; Text Editor's text area turns it off; the demo's Text page shows both; rings only after keyboard navigation are out of scope | the user's answer, 2026-12-24, option B of research/focus-ring-on-text-areas.md: a text area may need its ring, so the editor's typing area opts out, and any widget may |
| 2026-12-24 | R55 | The setting covers every place the widget's own focus lands (a radio group's options, a tab view's tabs, a breadcrumb bar's segments, a split view's divider), never a widget the app put inside it | spike-2 spec-reviewer 2: as written, a `RadioGroup`'s call would either change nothing or remove its options' rings, two visibly different builds |
| 2026-12-24 | R53 | A focus ring around a container is rounded only at its rounded corners, square at the others | spike-2 project-docs-reviewer 1: Q1's render tests need one answer |
| 2026-12-24 | R41 | toolkit-demo R24 (the ring) and scene-workers R6 (what a full connection keeps) added | spike-2 project-docs-reviewer 1, design-3 project-docs-reviewer 1: both earlier requirements change here |
| 2026-12-24 | R26, R40, Summary, Toolkit API (`StatusBar`), Glossary | A `StatusBar` made without a style is full-width and small; the short style is the opt-in, `StatusBarStyle::Short()`; the demo marks the full-width sample as the default | the user's answer, 2026-12-24, reversing the short default: more apps use the full-width bar, so the short one is the outlier |
| 2026-12-24 | R57 | The two text areas sit side by side, each an equal share of the line's width | spec-6 spec-reviewer 1: the layout was unstated |
| 2026-12-24 | R41 | The text-editor entry names R4, the requirement R56 changes | spec-6 project-docs-reviewer 1 |
| 2026-12-26 | R41 | toolkit-demo's Accessibility roles gets a `Now: toolkit-polish R18, R50` line | rebuild-1 project-docs-reviewer 1 |
| 2026-12-25 | R10 | A disabled text field or text area dims its text | batch 1: the field has a disabled fill, so its text follows R6's shared color; controls.png shows it |
| 2026-12-30 | R21, R22 | `Now: grid-cell-editor R7` lines: the outline's color follows the cell editor's focus too | grid-cell-editor R14, build batch 5, entry 5.1 |
| 2026-12-31 | R21 | A `Now: grid-editor-follow-ups R18` line: the outline goes around the grown cell editor | grid-editor-follow-ups R23 |
| 2027-01-01 | R10 | A `Now: basic-widgets R4` line: a progress bar's percentage label dims | basic-widgets R46 |
