# Spec: toolkit-polish

## Summary

This task fixes the look and behavior faults found in the toolkit demo after
toolkit-showcase, and gives the status bar two styles. Any widget can now be
disabled, and its whole subtree draws and behaves as disabled. A label can
be linked to the control it names. Every disabled control, and its label,
draws in one shared disabled color. A grid with a selected cell draws no
focus ring. The stack sidebar's search field fills the sidebar. The status
bar gets a **short** style, the default, holding one text, and a
**full-width** style, a row the app fills with widgets of its choosing, which
Files, Spreadsheet and Text Editor use. A bar has one of two fixed sizes,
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
  inner selection as its focus indicator (R21 to R24).
- The stack sidebar's search field width (R25).
- Status bar styles and sizes, the full-width bar's widgets, messages and
  shown setting, and their use in Files, Spreadsheet and Text Editor (R26 to
  R36, R42, R43, R45).
- The text area's caret report (R44).
- Check marks on menu bar items, and the check gutter of every menu,
  pop-up menus included (R46 to R50).
- The demo's new examples (R37 to R40, R51), and the documents the changes touch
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
- Right-to-left mirroring of the status bar. Leading means left here.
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
- **R5:** Assistive tools see a widget disabled through an ancestor as
  disabled, in the same way they see a control disabled itself.
- **R6:** A disabled `Label` draws its text in the shared disabled color,
  whatever color the app gave it: `text.body`, `text.secondary`,
  `text.title`, another role, a token or `#rrggbb`. Its font does not
  change.
- **R7:** A `Label` that is enabled in its window, and is unlinked or linked
  to a control that is enabled in its window, draws as it does today and
  never dims.
- **R8:** A disabled `Switch` draws its text in the shared disabled color.
  Its track and knob draw as today's disabled switch does.
- **R9:** A disabled `Checkbox` draws its text in the shared disabled color.
  So does each option of a disabled `RadioGroup`.
- **R10:** A widget with no disabled look of its own draws unchanged when it
  is disabled. Such widgets include `Image`, `AppIcon`, `Separator`,
  `ProgressBar`, and the fill and border a container is given.

### Shared disabled color and disabled looks

- **R11:** In both variants, these parts are drawn in the shared disabled
  color: a disabled label (R6), a Switch's or choice's text (R8, R9), the
  border of a disabled choice, the fill of a disabled on or mixed checkbox,
  the dot of a disabled on radio option, and the text of a disabled `Link`,
  which drew in `text.secondary` before (toolkit-parts' Link look). No part
  gets a disabled color of its own.
  `ink-disabled` is a new token, dark enough to read as label text: about
  3 : 1 against `panel` in each variant, starting at `#8a93a3` light and
  `#6b7386` dark, its final values set from a look in QEMU during the spike.
  The `disabled` token keeps its value (`#cfd5e0` light, `#2c3340` dark),
  so the fills that stay light keep it: `button.fill.disabled`,
  `button.destructive.fill.disabled` and the switch tracks.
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
- **R18:** Assistive tools read a linked control's accessible name as its
  label's text. With several linked labels, they read the texts joined by
  one space, in the order the labels were linked. The name the app gives
  with `SetLabel` takes precedence over linked labels, as HTML's
  `aria-label` does over `<label for>`. The control also has a labelled-by
  relation to each of its linked labels.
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
- **R22:** While a grid with a selected cell does not have focus, the cell's
  outline is drawn in the new role `grid.selection.inactive`.
- **R23:** A focused `grid` node with no rows or no columns, such as one a
  client sends over the app interface, draws the focus ring, as today.
  `Grid::SetSize` refuses such a size, so this is tested at the display
  worker.
- **R24:** A screen never shows more than one focus indicator that looks
  active. Any node can use its inner selection as its focus indicator in
  place of the ring. The display draws this from a node property, not from
  a check of a widget kind (ADR 0032). The toolkit sets the property for
  `Grid`; it has no public toolkit call.

### Sidebar search

- **R25:** In full mode, a stack sidebar's search field fills the width
  between the sidebar's padding at every sidebar width. It follows the
  divider as the user drags it. In compact mode, search stays an icon, as
  today.

### Status bar styles

- **R26:** A `StatusBar` has one of two styles, short or full-width. The
  short style is the default. The app chooses the style when it makes the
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
  widget it ends, as today's bar does, with its edge line on.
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
- **R50:** Assistive tools read a checkable item's checked or unchecked
  state, as they read a `Checkbox`'s, following each change. An item that is
  not checkable has no such state.

### Demo

Each new example follows toolkit-showcase's layout rules. Variants of one
widget share a line.

- **R37:** On the Controls page, the Button section's second line holds
  `Delete` and a disabled `Delete`, both with `button.destructive.fill`.
- **R38:** The Checkbox section's first line holds `Checkbox`, a disabled
  off `Disabled`, and a disabled on `Disabled on`.
- **R39:** The Behavior page gains two sections after Reflow:
  - **Linked label:** a line holding a label `Name` linked to a text field
    with the placeholder `Your name`, then a switch `Field enabled`, on at
    first. Turning the switch off disables the field, and the label dims
    with it.
  - **Disabled container:** a switch `Group enabled`, off at first, above a
    column bordered in `field.border` with padding 12. The column holds a
    label `Shipping`, a checkbox `Gift wrap`, a radio group `Standard`,
    `Express`, a text field with the placeholder `Postcode` and a button
    `Apply`. All of them dim and take no input while the switch is off.
- **R40:** On the Window parts page, the section `Toolbar and status bar`
  becomes two sections:
  - **`Toolbar and status bar (short, the default)`:** today's 160-high
    framed sample, with a short bar showing `Search: <text>`, hidden while
    the search is empty. The sample no longer calls `SetEdgeLine` (R33).
  - **`Full-width status bar`:** a 160-high framed sample ending in a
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
  - `docs/specs/files-app/spec.md` R26.
  - `docs/specs/adoption/spec.md` R14: its "no edge line" and its bar's
    contents (R36).
  - `docs/specs/text-editor/spec.md`: the View menu (R43).
  - `docs/specs/spreadsheet/spec.md`: the status bar is in scope now.
  - The role tables in the toolkit's and the display service's
    `docs/reference.md`, their `MenuItem`, `PopUpMenu` and `menu-item` rows,
    and the toolkit's how-to for status bars, linked labels and check marks.
  - `src/services/org.solibre.desktop/docs/reference.md`: menu bar menus
    may have checked items, and the check gutter (R48).
  - `src/applications/org.solibre.files/docs/reference.md`: the status bar
    row's height (R45).
  - `src/applications/org.solibre.text-editor/docs/reference.md`: the bar's
    contents (R36) and the View menu (R43).
  - `src/applications/org.solibre.demo/docs/reference.md`: the Window parts
    row (R40, R51), the Behavior page's new sections (R39) and the View
    menu (R51).

  Each change follows the project's `Now: toolkit-polish R<n>` convention.

## Interfaces

### Toolkit API

| Class | Calls |
| --- | --- |
| `Widget` | `SetEnabled(bool)` (the own setting); whether it is enabled itself, and whether it is enabled in its window (R1 to R4) |
| `Label` | `SetFor(Widget&)`, `ClearFor()` (R15) |
| `StatusBar` | a style value given to the constructor, short by default (R26): `StatusBarStyle::Short()`, or `StatusBarStyle::FullWidth(size)` with size small or large, an enum, small by default, so only the full-width style takes a size (R45); `Add`, `Insert`, `Remove` and `Clear` as `Toolbar`'s, for a full-width bar (R30); the shown setting and whether it is on (R42); `SetText` and `SetEdgeLine` (R33), `ShowMessage` and `ClearMessage` as today |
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
| `choice.fill.on.disabled` (changed from `disabled`) | `ink-disabled` |
| `button.destructive.fill.disabled` | `disabled` |
| `button.destructive.text.disabled` | `ink-soft` |
| `grid.selection.inactive` | `ink-soft` |

`drawing/roles.h` lists each role.

### Status bar looks

| Style | Look |
| --- | --- |
| Short | small, 22 high (R45), padding 0 8, text in `font.body` and `text.secondary`, one line; fill `panel`; a 1-unit `line` border on its top and trailing edges; radius 6 at its top trailing corner, square elsewhere |
| Full-width | 22 high when small, 32 when large (R45); a row with padding 0 8 and a gap of 8 (R30); no fill of its own; a message in `font.body` and `text.secondary`, one line; its edge line a separator along its top |

### Menu check gutter

The check gutter is a 16-unit column for the mark, then the item's 16-unit
gap, before the title, inside the item's padding of 12, as today's pop-up
check column (toolkit-showcase R25). The mark is centered in its column, in
the title's font. No new role is added (R49).

### Accessibility

A control with linked labels has the labelled-by relation (R18). A widget
disabled through an ancestor has the disabled state (R5). A checkable item
has the checked state (R50).

### App interface

Each interface whose messages change goes up one version and keeps the
earlier version's messages, as toolkit-parts R14 did. At least these change:
a node's enabled state passed down the tree, the inner-selection focus
property, the label link, the status bar's overlay placement, the text
area's caret report, the new roles, and a menu bar item's checkable and
checked state, which today's rule refusing a checked item outside a pop-up
menu no longer refuses. The menu bar's menus are drawn by the desktop from
the items its `menu` windows carry (ADR 0027), so the display core's menu
message to the desktop carries each item's checkable and checked state too.

## Quality requirements

- **Q1:** Render tests pin each look in the light and dark variants: R6, R8,
  R9, R11 to R14, R21 to R23, R25, R27, R29 to R32, R36, R42, R45, R48 and
  R49. Each test names its ids.
- **Q2:** After `make run`, every behavior of R1 to R51 works in QEMU under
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
