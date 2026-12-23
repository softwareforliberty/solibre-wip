# Design: toolkit-showcase

## Kind of software

Kinds and conventions as in toolkit-parts' and file-libraries' designs,
which this extends:

- **OS components** (the OS components guide): the scene worker and the
  display core stay pure cores with thin edges, one single-threaded loop
  each; the worker gains two node kinds and generic node properties.
- **System library** (the Libraries guide): the toolkit, behind its public
  headers and export list; every new part is public API for app authors.
- **Apps and libraries** (the Desktop applications guide, at small-app
  scale): the demo, rebuilt as eight pages; the file-chooser library's
  sidebar view.
- **Build tooling and tests:** the Makefile, protogen's schemas, the gate's
  rules, the audit's harnesses, the reference cases and the smoke test.

`<D>` is `src/services/org.solibre.display`; `<C>` and `<W>` its
`display-core/` and `display-worker/`; `<K>` `src/libraries/org.solibre.toolkit`;
`<FC>` `src/libraries/org.solibre.file-chooser`; `<FO>`
`src/libraries/org.solibre.file-operations`; `<T>` `src/icons/org.solibre.icons`;
`<DM>` `src/applications/org.solibre.demo`.

## Approach

**Compose first; a node kind only for state the worker changes**
([0032](../../adr/0032-new-widgets-compose-from-generic-node-properties.md)).
What each new part is made of:

| Part | Made of | New in the worker |
| --- | --- | --- |
| Sidebar list | a `scroll` of a column `box` of `button` rows, each an `image` and a `text`, a parent's arrow an inner `button`; headers `text` | `focus-stop` on the column (one Tab stop); `key`'s `focus` |
| Page stack | a `box` of pages, all `hidden` but one (as `TabView`) | none |
| Split view | a `none` `box` of two layers: a row `box` [pane, `divider`, content column], and the overlay layer | the `divider` kind; stretched children of a `none` box; `report-size` |
| Stack sidebar | a sidebar list, `SearchField`, `Button`s, `Separator`s, a `PopUpMenu` | none beyond the above |
| Checkbox, Radio group | a `choice` node (shape `box` or `radio`) holding a `text` | the `choice` kind |
| Select | a `button` of a `text` and an `image`, opening a `PopUpMenu` | `menu-item`'s `checked` |
| Tooltip | a property of any node | `set-tooltip`; the worker draws it |

The page switch, the sidebar's selection, search, expansion and modes all
wait for the app (spec Assumptions); only the choice's flip, the divider's
drag and the tooltip run in the worker, as R9, R22, R23 and R47 ask.

**The sidebar list is its own class, `SidebarList<T>`,** a header template
over an untyped exported core, as `PopUpMenu<T>` is: its rows, values and
calls share nothing with `List`'s built-on-demand rows, so one class would
hold two unrelated jobs. R34 counts `SidebarList` as it counts
`StackSidebar`.

**The stack sidebar is a widget in the split view's sidebar pane,**
made by `StackSidebar::Attach(application, split, stack)`. It shows its full view or its
compact strip by its mode, asks the split view to collapse the pane (hidden
mode), to set a content bar holding the menu button (R19), and to show the
sidebar as the overlay: the split view's `detail` `SetOverlaid(true)` moves the sidebar
widget from the pane into the overlay layer, at the pane's last full width,
the pane staying as it was (48 wide and empty while compact, collapsed
while hidden), and back on `false`. Not chosen: a pane that always floats
over a spacer, whose width the divider would have to set on two nodes.

**One source of truth per state.** Rows, expansion, search and selection
live in the pure `sidebar_rows`; mode, thresholds, the mode the button
showed and the overlay in the pure `sidebar_modes`. The views are rebuilt
from them, so R8, R21's crossing rule and R5's collapse rules are tested
without a worker. The stack sidebar derives one row table from its pages
(the pure `sidebar_table`), with one page-row lookup, and its full list and
its compact strip both render from it, so the two never differ in what rows
they show. The stack sidebar registers its watchers after `Attach` places
it and clears them in its destructor, and the split view clears its panes
before its content, so the sidebar leaves the page stack while it is alive.

**The tooltip is drawn by the worker inside the window,** after the tree
and focus rings, from a node's tooltip text, so it shows while the app is
busy (R47). Not chosen: a pop-up window through the core (outside the
window, which R47 doesn't want) or app-side nodes (which wait for the app).

Not chosen, overall: `Checkbox` on the `switch` kind (another look and a
third state bolted onto a kind with one); a `sidebar` node kind holding the
rows in the worker (spec Assumptions: the worker would hold rows and
search); a `radio-group` kind building its options' texts in the worker.

### Spike first

The spike builds these, each to a passing test or a finding:

1. **Compact and auto modes with search and nesting:** a `StackSidebar` of
   the demo's pages against the whole worker: each threshold crossed both
   ways with the overlay open and after the mode button, the search button
   in compact mode, a child row selected then its parent collapsed, Enter
   in search while compact.
2. **The overlay:** the sidebar moved between the pane and the overlay
   layer keeping its search text, selection and list scroll; the `none`
   box's stretched layers; the scrim's click closing it; focus back to the
   opener.
3. **The pop-up from the strip:** `beside` placement of a pop-up and a
   tooltip, kept on screen by the core near the window's bottom edge.
4. **The new kinds:** a radio group as one Tab stop with arrows and a
   group serial against a busy app's `set-choice`; a divider dragged while
   the app is stopped, its pane's width rule, cursor and disabled state.
5. **The tooltip:** its rest timer, each way it goes, and placement at
   each window edge, while the app is stopped.
6. **Files' sidebar on `SidebarList`:** Files' and the Save and Open
   windows' references unchanged, and a 512-row list within the window's
   4,096 nodes.

## Components

### Documents

- **Job:** R39, R40, R45, the glossary and records.
- **Interface:** `docs/architecture/gui.md` as R39 says, and its Protocol
  section naming app version 9 and worker version 8; ADR 0032;
  `docs/README.md` links this spec's folder and 0032; `<K>/docs/` (R40),
  `<DM>/docs/`, `<FC>/docs/`, `<T>/docs/`, `<D>/docs/` (the new messages,
  kinds and properties); the toolkit's `Doxyfile` over the new headers.
  Now lines (R45's list, each with a change log row, in the commit of the
  part it describes), and these the design finds: scene-workers spec
  Interfaces and messages and Outbox (the messages below, kept `chosen`,
  `divided`, `box-sized`), Scene nodes (`choice`, `divider`, tooltip,
  `focus-stop`, `report-size`, a `none` box's stretched children) and Tree
  rules (`set-tooltip` on a node of any kind; a `focus-stop` inside its
  box, a divider's pane a sibling box, a radio choice never mixed);
  toolkit-parts R24 (`beside` placement, R25's checked items) and R14
  (app version 9, worker version 8); desktop's Menus look (the check
  column); toolkit-demo Scene nodes and App interface; toolkit-parts
  design's Demo component; desktop's Smoke test (`focus-demo`,
  `about-demo` retaken: the window is larger). The toolkit's `error.h`
  comment on `kNotPermitted` gains the attached split view (R10).

### Schemas: `<D>/protocol/`

- **Job:** spec App interface, R9, R12, R22 to R25, R47, Accessibility
  roles.
- **Interface:** `app.kdl` version 9, version 8's messages kept:

  | Change | Fields |
  | --- | --- |
  | `node-kind` | `choice` 11, `divider` 12 |
  | `menu-item` | gains `checked` bool (pop-up items only, R25) |
  | `set-box` | gains `focus-stop` i32 (-1, or a control inside the box that is its one Tab stop) and `report-size` bool |
  | `key` (worker) | gains `focus` i32: the focused control, or -1 |
  | `open-pop-up` | gains `beside` i32 (-1, or a node whose trailing edge the menu sits 4 units after, its top at the anchor's) |
  | `focus-field` | takes any control that takes focus, not only a field |
  | `set-choice` 81 (app) | `window`, `node`, `item`, `container`, `shape` (`box`, `radio`), `state` (`off`, `on`, `mixed`), `enabled`, `seen` |
  | `chosen` 82 (worker) | `window`, `node`, `serial`, `state` |
  | `set-divider` 83 (app) | `window`, `node`, `item`, `pane` (a sibling box), `width`, `min`, `max` (0 to 4,096), `enabled`, `seen` |
  | `divided` 84 (worker) | `window`, `node`, `serial`, `width` |
  | `set-tooltip` 85 (app) | `window`, `node`, `text` (0 to 255, empty removes), `beside` i32 (-1 below the node) |
  | `scroll-to` 86 (app) | `window`, `node` (a scroll), `target` |
  | `box-sized` 87 (worker) | `window`, `node`, `width`, `height` |

  `worker.kdl` version 8: `cursor-shape` gains `across` 3.
- **Entry points:** as now: the generated `protocol/app.h` and
  `protocol/worker.h`.

### Scene rules: `<D>/scene/`

- **Job:** the rules the toolkit refuses with and the worker rejects with
  (Limits, R25, R47, Accessibility roles).
- **Interface:** `rules.h`: roles gain `checkbox`, `radio-group`, `radio`,
  `select`, `separator`, `heading`; a tooltip is empty or 1 to 255 bytes
  of display text; a divider's `pane` is a sibling box, `min` ≤ `max`; a
  `focus-stop` names a node inside its box; a radio `choice` is never
  `mixed`; a radio group is the radio choices under one parent, the one
  statement of it the worker and the toolkit's dispatch both use. `menus.h`: `CheckPopUpItems` allows `checked`, and a `set-menu`,
  `focused-menu` or `menu` window item that is checked is a rule broken;
  the look's check column (16). `limits.h`: sidebar list rows 512,
  keywords 16 of 64 bytes, radio options 2 to 16, pages 64, thresholds
  4,096. `kept_messages.h`: `chosen` kept as `flipped`; `divided` and
  `box-sized` the latest per node.
- **Entry points:** as now.

### Drawing and themes: `<D>/drawing/`, `<D>/themes/`

- **Job:** Stock widgets' looks.
- **Interface:** `solibre.kdl` gains font `heading` (Inter, 18, 600) and
  roles `font.heading` → `heading`, `choice.fill` → `panel`,
  `choice.fill.disabled` → `clear`, `focus.ring` and `field.border.focus` →
  `focus` (new tokens `focus` and `clear`; every focus ring and focused
  field border in every window is drawn from these two roles, and no
  widget, app or drawing code holds a focus color of its own), `choice.border` → `ink-soft`, `choice.fill.on` → `accent`,
  `choice.fill.on.hover` → `accent-hover`, `choice.fill.on.pressed` →
  `accent-press`, `choice.fill.on.disabled` → `disabled`, `choice.mark` →
  `on-accent`, `choice.mark.disabled` → `panel`; `theme`'s required roles gain them. The tooltip uses the
  `menu.*` roles, the divider `separator`, headers `text.secondary` and
  `font.window.title`.
- **Entry points:** as now.

### Display core: `<C>/core/`

- **Job:** R9's cursor.
- **Interface:** `router` maps the worker's `across` to
  `CursorShape::kHorizontal`; `app_sessions` speaks worker version 8.

### Scene worker core: `<W>/core/`

- **Job:** R9, R12, R22, R23, R25, R47, and the generic properties' worker
  side (R4, R13, R17, R20, R21).
- **Depends on:** as now.
- **Interface:**
  - `scene_tree`: `ChoiceProps {container, shape, state, enabled,
    serial}`, `DividerProps {pane, width, min, max, enabled, serial}`;
    `BoxProps` gains `focus_stop`, `report_size`; `Node` gains `tooltip
    {text, beside}`; `Choose(window, node, state)` and `Divide(window,
    node, width)` write the worker's change into both copies, as `Flip`
    does; a `set-choice` or `set-divider` whose `seen` is below the node's
    serial (a radio option's: its group's) keeps the worker's state; a
    `scroll-to` joins `CommitResult::scrolls`.
  - `interaction`: a press on a `choice` (box or text) flips it (off→on,
    on→off, mixed→on), Space on a focused one too; a radio option turns
    its siblings off; Up/Left and Down/Right on a focused radio option
    select the previous and next, wrapping (`Effects::choices`). A left
    press within 3 units of an enabled divider grabs it, motion sets its
    width within `min` and `max` (`Effects::dividers`); `CursorOver` gives
    `across` there. Keys not taken carry the focused control.
  - `focus`: a `choice` is focusable; a radio group is one stop, its `on`
    option; a box with a `focus-stop` is one stop, that node, and focus
    inside it follows the stop when the app moves it.
  - `layout`: a divider's pane takes the divider's width, whatever its own
    item says, through pane widths handed to the placer, the tree left
    read-only and uncopied; a child of a `none` box with `grow` above 0 takes the box's
    inner width, with `align-self: stretch` its inner height; each
    `report-size` box whose size changed since its last report, and on its
    first layout, gives a `box-sized`.
  - `tooltip` (new, pure): the innermost node under the pointer with a
    tooltip, disabled or not; shown after it rests 500 ms; gone on leave,
    a press, a key, the node hidden or gone; another node's shown at once
    while one shows; `Place(window, node box, beside box, text width)` by
    R47 and Stock widgets. `scene_draw` draws it last, cut with an
    ellipsis at the window's width; `window_scene` holds its deadline in
    the loop's timers.
  - `pop_up_menu`: the check column when any item is checked (R25);
    `beside` placement.
  - `window_scene`: a wheel as now (toolkit-demo R38, R12); `scroll-to` scrolls the target's top to the view's top after
    layout, as far as the content allows; `chosen`, `divided`,
    `box-sized` sent through `Worker::ToApp`.
  - `scene_draw`: the choice's mark in its leading 16 × 16 (the toolkit
    pads 24), by Stock widgets; the divider a 1-unit `separator` line.
- **Entry points:** as now: each header in `<W>/core/`.

### Toolkit: `<K>/`

- **Job:** every toolkit row of the spec's Toolkit API; R1 to R25, R47.
- **Depends on:** as now.
- **Interface, public (new headers unless said):**
  - `sidebar_list.h`: `RowIcon` (`Stock(StockIcon)`, `Bundle(name)`, the
    app's bundle icon), holding `std::variant<StockIcon, BundleIcon>`,
    never a placeholder or an empty name (ADR 0023); `SidebarRow<T> {title,
    std::optional<RowIcon> icon, value, keywords, children}`,
    `SidebarChild<T> {title, value, keywords}`; `ParentClick {kShowsPage,
    kOnlyExpands}`; `SidebarList<T>` (a final header template over the
    untyped exported `SidebarListCore`, in `solibre::toolkit` as
    `PopUpMenuCore` is, since `toolkit.map` hides `detail::*`; its row and
    key calls private, reached by `SidebarList<T>` and the key taker as
    friends): `SetRows(std::vector<SidebarEntry<T>>)`,
    an entry a header title or a row (R8: shown at the turn's end, the
    same value kept selected); `SetSelected(std::optional<T>)`, checked
    against the latest `SetRows` even before it shows,
    `Selected()` giving `std::optional<T>`, `OnSelected(handler(T))`;
    `SetExpanded(T, bool)`; `SetParentClick`; `SetSearchText`. A value
    shown twice selects its first row.
  - `split_view.h`: `SplitView`: `SetSidebar`, `SetContent`, each giving
    the placed widget; `SetSidebarWidth`, `SetSidebarLimits(min, max)`,
    `SidebarWidth()`, `OnSidebarWidth(handler(int))`; `SetCollapsed(bool)`.
    Once a stack sidebar is attached, `SetSidebar`, `SetContent` and
    `SetCollapsed` give `kNotPermitted` and change nothing (R10). In `detail`, reached by the
    stack sidebar alone (a friend): `SetContentBar` (an optional bar above
    the content pane, none by default), `SetDividerEnabled(bool)`,
    `SetOverlaid(bool)`, and the watchers `WatchWidth` (`box-sized` of its
    root), `WatchSidebarWidth` and `WatchOverlayDismissed` (a click on the
    scrim), each one slot apart from the app's handlers.
  - `page_stack.h`: `PageStack`: `AddPage(content)` giving it,
    `SetShown(int)`, `Shown()`, `OnShown(handler(int))`; in `detail`, the
    stack sidebar's `WatchShown`, called on every change, `SetShown`
    included.
  - `stack_sidebar.h`: `SidebarPage {title, RowIcon icon,
    std::optional<std::string> header, keywords, children}`,
    `SidebarSection {title, keywords, ScrollView
    &view, const Widget &target}`; `SidebarMode` (`Full()`, `Compact()`,
    `Hidden()`, `Auto(narrow, wide)`, whose `Narrow()` and `Wide()` give
    `std::optional<int>`, set only for auto); `StackSidebar::Attach(Application &,
    SplitView &, PageStack &)` giving the stack sidebar it puts in the pane;
    `SetPage(index, SidebarPage)`, `AddFooterPage(index)`,
    `AddFooterAction(title, RowIcon, handler)`, `SetSearch(bool)`,
    `SetMode(SidebarMode)`, `Mode()`, `OnModeChanged(handler(mode))`,
    `SetParentClick`. Its search field never takes the first focus (R31).
  - `checkbox.h`: `CheckState {kOff, kOn, kMixed}`; `Checkbox` as the spec
    gives it. `radio_group.h`: `RadioGroup`. `select.h`: `Select<T>`, a
    final header template over the untyped exported `SelectCore` widget
    (in `solibre::toolkit`, as `SidebarListCore` is), its `Selected()`
    giving `std::optional<T>`.
  - `pop_up_menu.h`: `SetChecked(index, bool)`. `scroll_view.h`:
    `ScrollTo(const Widget &)`. `widget.h`:
    `SetTooltip(std::optional<std::string>)` (`std::nullopt` removes it;
    an empty or too long text gives `kOutOfRange`), `Tooltip()` giving
    `const std::optional<std::string> &` (ADR 0023). `stock_icon.h`: `kSidebar`, `kMenu`, `kSearch`,
    `kChevronRight`, `kChevronDown`. `toolkit.h` includes each.
- **Interface, inside:**
  - `core/` (pure): `sidebar_rows` (rows, kinds, parents, expansion, the
    search's Match and shown rows, R4's and R15's moves, R5's and R6's
    rules, R8's reselection by value); `sidebar_modes` (R17 to R21: the
    set mode, the thresholds, the mode the button showed, the overlay and
    what opened it, giving the pane's look, whether the overlay shows and
    whether the mode handler is told); `looks` gains Stock widgets' looks
    (the sidebar row's equal to `<FC>`'s sidebar button today).
  - `api/`: `sidebar_list`, `split_view`, `page_stack`, `stack_sidebar`
    and its private `sidebar_strip` (the compact strip), `choice`
    (`Checkbox`, `RadioGroup`), `select`; each widget's constructor names
    its class in its node, which `api/testing.h`'s `ClassesIn(widget)`
    reads (R34); a template's core writes the template's name
    (`SidebarList`, `Select`), never its own. `PopUpMenu`'s core gains
    `ShowBeside(anchor, beside)` and `Widget` a tooltip `beside`, both
    `detail`, for the strip. `window.cc`'s key path is generic: a widget
    that takes keys by focus registers a `detail` key taker for its
    focus-stop or control node; the window gives a key to the taker of its
    `focus` node first, then a list with its keys on, then Escape on a
    panel window, then `OnKey`, naming no widget type. `dispatch`: `chosen`, `divided`, `box-sized` to their
    widgets; a control focused through `focus-field`.
- **Entry points:** each public header; its tests also the `core/`
  headers named above.

### Icon theme: `<T>/`

- **Job:** R27.
- **Interface:** `sidebar.svg`, `menu.svg`, `search.svg`,
  `chevron-right.svg`, `chevron-down.svg`, rastered as the kind icons are;
  `core/icons`' `StockIconName` names them.
- **Entry points:** as now.

### File-chooser views: `<FC>/views/`

- **Job:** R35 to R38.
- **Interface:** `folder_view`: `BuildSidebar` makes a 168-wide
  `SidebarList<std::size_t>`, each row valued by its place's index in
  `Browser::Sidebar()`, its icon `StockIconOf(role)`; `RebuildSidebar`
  calls `SetRows`, then always `StyleSidebar`, which calls `SetSelected`
  with today's rule (so a pin added or removed never leaves a shifted
  index selected);
  `OnSelected` shows the folder as the button's click did. `place_buttons_`
  goes. `SidebarButton` (core) unchanged.
- **Entry points:** as now.

### Demo: `<DM>/`

- **Job:** R26, R28 to R33, R41, R48.
- **Interface:**
  - `main.cc` builds `SysFolders` and the home folder, and no pin store
    (the demo's windows show no pins), and passes `FolderSource &` and
    `home` to `RunDemo`, as Text Editor's `main.cc` does; `run_demo`
    makes the `FolderChooser` over them (R41) and gives `DemoWindow` it as
    `toolkit::FileChoosers &` alone, which the Windows & dialogs page opens
    Open and Save through, as the document layer does (ADR 0030), so the
    portal chooser can later sit beside it without the page changing; the
    render tests pass a fake `FileChoosers`.
  - `demo_window`: the window of R28: a `SplitView`, a `PageStack` of the
    eight pages, a `StackSidebar` from `core/pages`' table, the `About`
    footer action; `parts_page` goes.
  - `pages/` (new): `section.{h,cc}` (R29's page and section helpers:
    title, heading, line, widget, caption, separators; each line a row
    `box` whose children have minimum widths and `shrink`, so it fits 360
    units (R33): no wrapping container) and one file per page, each giving
    its `ScrollView` and its sections' widgets for the sidebar's children.
  - `core/` (pure): `pages` (the Demo window table: pages, headers,
    sections, keywords, icons, one source for the sidebar and the
    coverage test); `demo_state` gains the fruit checkboxes' rule
    (`All fruit` mixed, its click ticking or clearing all), the size,
    color, answer and chooser captions.
  - `icons/`: the eight page SVGs, `about.svg` and `placeholder.svg` (R26); `manifest.kdl` as R28's window.
- **Entry points:** `run_demo.h` for `main.cc`; `demo_window.h` and the
  `core/` headers for the demo's tests; `pages/` is named by
  `demo_window` and the demo's tests alone.

### Build: the Makefile

- **Job:** R26, R27, R41, R43, Q1.
- **Interface:** the toolkit's new sources and `toolkit.map`; `DEMO_ICONS`
  gains R26's ten, `ICONS_ICONS` the five; the demo's `_LINKS` gain
  file-chooser and file-operations, both manifests naming
  `org.solibre.demo`; the demo's `pages/` in its sources and test kinds;
  `update-references` runs the new cases.

### Smoke test: `scripts/on-audit/boot-smoke/display-screendumps.sh`

- **Job:** R44, Q4.
- **Interface:** each demo row clicks its page's sidebar row first; `demo
  frozen` split as the spec says; the three new rows after `demo undo`;
  `demo-boxes.txt` per page; every demo reference retaken, and
  `focus-demo` and `about-demo` (the larger window behind); `focus-click`,
  `demo-focus`, `settings-dark-focused` and every other reference or
  reference case showing a focus ring or focused field (the orange focus
  color). A builder who
  finds another reference changed names it, with its cause, in a change
  log row.

## Boundary types

- **App to worker:** `set-choice`, `set-divider`, `set-tooltip` become
  `ChoiceProps`, `DividerProps`, `Node::tooltip`, checked by `scene/rules`
  on receipt; `checked` items become the pop-up's check column.
- **Worker to toolkit:** `chosen`'s state becomes `CheckState` or a radio
  index in `choice`; `divided` the split view's width; `box-sized` the
  split view's width for `sidebar_modes`; `key`'s `focus` the widget the
  window routes to.
- **Toolkit core to views:** `sidebar_rows`' shown rows and selection,
  `sidebar_modes`' presentation, values `T` kept as ids in the untyped
  cores.
- **File chooser:** `SidebarButton` becomes a `SidebarRow<std::size_t>` in
  `folder_view` alone.

## Flows

- **A page row clicked** (R2, R13): the row's `button` → `region clicked`
  → `SidebarListCore` → `sidebar_rows` selects → `StackSidebar` →
  `PageStack::SetShown` → the next commit hides the old page, shows the
  new and fills the row (Q5); `WatchShown` comes back with the page
  already selected and changes nothing.
- **The app shows a page** (R13, stack to sidebar): `PageStack::SetShown`
  → `WatchShown` → `StackSidebar` → `sidebar_rows` selects that page's
  row, unless a child row of it is selected → the rows restyled in the
  same commit; no app handler is called (R2).
- **A child row** (R13, R12): as above, then `ScrollView::ScrollTo(target)`
  → `scroll-to` → the worker scrolls after layout.
- **Search** (R7, R16): an edit → `SearchField` → `SetSearchText` →
  `sidebar_rows` → rows rebuilt in the same commit; Enter (`submitted`)
  selects the first shown match.
- **Auto mode** (R21, R18, R20): a resize → the worker lays out →
  `box-sized` → the split view's `WatchWidth` → `sidebar_modes` → the full
  view, the strip, or the pane collapsed with the content bar's menu
  button; a menu-button click → `SetOverlaid(true)` → `focus-field` of the list's
  stop; Escape (the key's `focus` inside the overlay), a row, the scrim or
  the wide threshold → `SetOverlaid(false)` → focus back to the opener.
- **The strip's pop-up** (R17): a parent's icon clicked → `PopUpMenu`
  `ShowBeside(row, strip)` → `open-pop-up beside` → picked → selected.
- **A divider drag** (R9): press within 3 units → the worker grabs →
  motion → `Divide` → layout gives the pane the width → `divided` (kept
  latest) → `WatchSidebarWidth` (the overlay's last full width), then the
  app's `OnSidebarWidth`.
- **A checkbox** (R22): a click → the worker flips and draws →
  `chosen` → `Checkbox::OnToggled`; the demo's `All fruit` sets the
  others, which `seen` orders against a later flip.
- **A tooltip** (R47): the pointer rests on a node with one → after 500 ms
  the worker draws it → a press, key or leave removes it.
- **Files' sidebar** (R36, R37): a row clicked or chosen by R4's keys →
  `OnSelected(index)` → `ShowFolder`; a pin change → `RebuildSidebar` →
  `SetRows` → `StyleSidebar` → `SetSelected`.

## State and concurrency

One thread per program, as now. The worker owns each choice's state and
serial (a radio option's serial its group's), each divider's width and
serial, and the tooltip's hover, deadline and shown node. The toolkit owns
the rows, expansion, search and selection (`sidebar_rows`, one per list),
the mode and overlay (`sidebar_modes`), the shown page, and a select's
chosen value. After `StackSidebar::Attach`, the stack sidebar alone owns
the pane's collapse, overlay, content bar and divider state, through the
split view's `detail` calls; the app's `SetSidebar`, `SetContent` and
`SetCollapsed` are refused with `kNotPermitted`, and its `SetSidebarWidth` still sets
the pane's full width. The shown page's one source is `PageStack`; the
stack sidebar follows it through `WatchShown`. The stack sidebar's
watchers are slots apart from the app's handlers, so neither overwrites
the other. A stack sidebar is owned by its split view (in its pane or
overlay layer) and holds references to that split view and its page
stack, both of which outlive it; its destructor calls neither.

## Errors

- **Worker:** each broken rule of `scene/rules` is a protocol error on
  receipt, as now.
- **Toolkit:** `Error::kOutOfRange` for every range of Limits, R1's,
  R11's, R12's, R21's, R23's and R24's refusals, each changing nothing and
  sending nothing; `kNotPermitted` for `SetSidebar`, `SetContent` and
  `SetCollapsed` on a split view with a stack sidebar attached (R10);
  `kIconUnreadable` from a row's icon, which the list shows as an empty
  image in the icon's place.
- **Apps:** the demo and the file chooser drop the refusals that can't
  happen with their fixed values (`Ignore`), as today.

## Dependencies

None new. Guides: the brief's; KDL, SVG and PAM have none.

## Testing

- **`toolkit-core`:** `sidebar_rows` (R4 to R8, R15, R16: every key, each
  search case of R42, collapse with a selected child, both parent
  options, R8 by value); `sidebar_modes` (R17 to R21: each mode, each
  threshold both ways with and without the overlay and a mode the button
  showed, each way the overlay closes).
- **`toolkit-api`:** each new widget against the fake worker: each
  refusal before sending, R2's handler calls, R11's hidden pages, R24's
  keys and nothing chosen, R25's column, `SetTooltip`'s limits, the key
  path's order (R4's "reaches no other list"), R10's refusals once
  attached, an app's `SetShown` reselecting the row and an app's
  `OnSidebarWidth` and `OnShown` leaving the stack sidebar working.
- **`worker-core`:** `choice` (each flip, radio arrows, one Tab stop,
  `seen` against a group serial), `divider` (limits, disabled, pane width,
  cursor), `focus-stop`, `report-size`, the `none` box's stretched
  children, `scroll-to` and the wheel (R12), `tooltip` (delay, each way it
  goes, placement at each edge, `beside`), the checked pop-up.
- **`worker-render`:** Reference cases `controls 2`, `split view`,
  `tooltip`; `pop-up menu` retaken.
- **Demo:** `demo-render` the demo's cases; the coverage test (R34): the
  public widget classes from a scan of `<K>/include/` (each class deriving
  from `Widget` or `Dialog`, through any base, skipping `detail::`
  classes, a template counted by its own name), the explicit four, against
  `ClassesIn` of each page's tree, the window and the menu bar, and a
  tooltip on some page.
- **`file-chooser-render`:** Files' and the Save and Open windows'
  references unchanged (R38, Q3); R4's keys on the sidebar; R37's rebuild.
- **`display-core`:** `across` maps to the horizontal cursor.
- **Audit:** version 9 and 8 seeds and harness cases for each new or
  changed message (Q2); gcovr (Q1); the smoke test (R44, Q4).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Toolkit (`sidebar_list.h`, `looks`), Scene rules (`limits.h`) |
| R2 | Toolkit (`sidebar_list`, `sidebar_rows`) |
| R3 | Toolkit (`sidebar_rows`, `looks`) |
| R4 | Toolkit (`sidebar_rows`, `window.cc`), Scene worker core (`focus-stop`, `key` focus), Schemas |
| R5, R6 | Toolkit (`sidebar_rows`, `sidebar_list`) |
| R7 | Toolkit (`sidebar_rows`) |
| R8 | Toolkit (`sidebar_rows`, `SidebarListCore`) |
| R9 | Scene worker core (`divider`, `layout`, `interaction`), Display core, Toolkit (`split_view`), Schemas |
| R10 | Toolkit (`split_view`, `stack_sidebar`) |
| R11 | Toolkit (`page_stack`) |
| R12 | Toolkit (`scroll_view`), Scene worker core (`window_scene`), Schemas |
| R13, R14 | Toolkit (`stack_sidebar`, `page_stack`) |
| R15 | Toolkit (`stack_sidebar`, `sidebar_rows`) |
| R16 | Toolkit (`stack_sidebar`, `sidebar_rows`) |
| R17 | Toolkit (`sidebar_strip`, `sidebar_modes`, `PopUpMenu` `ShowBeside`), Scene worker core (`pop_up_menu`, `tooltip`) |
| R18, R19, R20, R21 | Toolkit (`sidebar_modes`, `stack_sidebar`, `split_view`), Scene worker core (`layout`, `report-size`) |
| R22, R23 | Toolkit (`choice`), Scene worker core (`choice`, `focus`), Drawing and themes, Schemas |
| R24 | Toolkit (`select`, `window.cc`) |
| R25 | Toolkit (`pop_up_menu.h`), Scene worker core (`pop_up_menu`), Scene rules (`menus.h`), Schemas |
| R26 | Demo (`icons/`), Build |
| R27 | Icon theme, Toolkit (`stock_icon.h`), Build |
| R28 | Demo (`demo_window`, `manifest.kdl`) |
| R29, R30 | Demo (`pages/`, `core/pages`) |
| R31 | Demo, Toolkit (`stack_sidebar`) |
| R32 | Demo |
| R33 | Demo (`pages/section`) |
| R34 | Demo (coverage test), Toolkit (`ClassesIn`) |
| R35, R36, R37, R38 | File-chooser views |
| R39, R40 | Documents |
| R41 | Demo (`main.cc`, `run_demo`, `windows_page`), Build |
| R42 | Testing |
| R43 | Testing, Build |
| R44 | Smoke test |
| R45 | Documents |
| R46 | every component |
| R47 | Scene worker core (`tooltip`, `scene_draw`), Toolkit (`widget.h`), Scene rules, Schemas |
| R48 | Demo (`pages/controls_page`) |
| Q1 | Build, Testing |
| Q2 | Testing (audit), Schemas |
| Q3 | File-chooser views, Testing |
| Q4 | Smoke test |
| Q5 | Toolkit (`sidebar_rows`, `sidebar_modes`) |

## Boundary rules

Each is a `check-lines.sh` rule run by `gate.bash`, with a breach patch in
`scripts/breaches/` that it refuses, landing in the first batch before the
code it covers; the earlier rules stand.

- **The worker's node kinds are listed** (`node-kinds`, new, ADR 0032):
  in `<D>/protocol/app.kdl`'s `node-kind` enum, a `value` naming a kind
  other than the thirteen (`box` to `grid`, `choice`, `divider`). Breach:
  `value "sidebar" 13`.
- **The sidebar's cores are pure** (`toolkit-escape`, widened):
  `<K>/core/sidebar_rows` and `sidebar_modes` name standard headers and
  `core/` alone, not the `scene/` and `protocol/app.h` headers the rest
  of `core/` may. Breach: `"protocol/app.h"` in `core/sidebar_rows.cc`,
  which only this narrowing refuses.
- **Public headers are self-contained** (`toolkit-public-include`): over
  every new public header. Breach: `"core/sidebar_rows.h"` in
  `sidebar_list.h`.
- **The demo uses public APIs** (`app-include`, a demo branch of
  `app_allowed`): `<DM>/core/` names standard headers and its own; the
  demo's other files also the toolkit's public headers, `"core/..."`, and
  (`demo_window` and `pages/`) `"pages/..."`; `run_demo` alone also
  `<solibre/file-chooser/folder_chooser.h>` and
  `<solibre/file-operations/ports.h>`; `main.cc` as now. Breach:
  `<solibre/file-chooser/folder_chooser.h>` in `pages/text_page.cc`,
  which today's default case allows.
- **Links** (`check-bundles.sh`): `app-links` lets the demo link
  file-chooser and file-operations; `links` adds them to the demo's.
  Breach: the existing `app-links.patch` still refused.
- **The worker opens no path:** its allow-list unchanged.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-22 | Stock widgets' looks, worker frame | `choice.fill` → `panel`, `choice.fill.disabled` → new token `clear`, `choice.border` → `ink-soft`; new token `focus` and `focus.ring` → `focus`; a choice's mark box uses motion slots 5 to 7 of its own (fill, border, mark), not the container's fill slot 0; the ring of a `choice` goes round its mark box; a radio on keeps the white fill with an `accent` dot and border | The shared slot 0 made the choice's own box show the mark's fill (box-wide background, solid blue when on); ring contrast and the macOS look were asked for after the guest try-out |
| 2026-12-22 | Scene worker core (`layout`, `window_scene`) | A divider pane's width reaches the placer as an override, with no tree copy; the wheel keeps toolkit-demo R38 | Spike review (architecture-reviewer 10, performance-reviewer 1; spec-reviewer 8) |
| 2026-12-22 | Scene rules | The radio group rule is stated once in `scene/rules` | Spike review (architecture-reviewer 12): written in the worker and the toolkit's dispatch |
| 2026-12-22 | Drawing and themes, Smoke test | `field.border.focus` joins `focus.ring` on the `focus` token, the one source of every focus color; focused references in every window retaken | Spike review (spec-reviewer 14): the user chose a system-wide orange ring from one place |
| 2026-12-23 | Approach, Toolkit (`sidebar_list.h`, `select.h`) | A parent row is a row of an arrow button beside its row button; `SidebarListCore` and `SelectCore` are exported in `solibre::toolkit`, their row and key calls private to friends; `RowIcon` holds a variant. The spike's other departures (tooltip as frame nodes, keyword coverage test, per-widget focus counting) revert to this design | Spike review (architecture-reviewer 7 and 9, project-docs-reviewer 2): `kControlUnderButton`; `toolkit.map` hides `detail::*`; ADR 0023 |
| 2026-12-23 | Approach, Toolkit (`stack_sidebar`) | The full list and the compact strip render from one row table with one page-row lookup; `Attach` takes the `Application` as well | Spike review (architecture-reviewer 2): two derivations drifted, the user's full/compact mismatch |
| 2026-12-22 | Demo (`icons/`), Build | `about` and `placeholder` icons | Spike review (spec-reviewer 17): R26 |
| 2026-12-23 | State and concurrency | The stack sidebar registers its watchers after `Attach` places it and clears them in its destructor; the split view clears its panes before its content | Spike review (resource-leak-reviewer 2): a failed `Attach` left watchers on freed memory |
| 2026-12-23 | Toolkit (`split_view.h`, `stack_sidebar.h`), Errors | `SetContent` also gives `kNotPermitted` once a stack sidebar is attached; `SidebarMode::Narrow()` and `Wide()` give `std::optional<int>`; an unreadable row icon keeps its place as an empty image | Fix round 1 (bug-reviewer 2, project-docs-reviewer 1, spec-reviewer 3): a freed page stack, a sentinel 0, an unchanged look |
