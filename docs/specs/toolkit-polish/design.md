# Design: toolkit-polish

## Kind of software

Kinds and conventions as in toolkit-showcase's design, which this extends:

- **OS components** (the OS components guide): the scene worker and the
  display core stay pure cores with thin edges, one single-threaded loop
  each; the worker gains generic node properties and no node kind.
- **System library** (the Libraries guide): the toolkit, behind its public
  headers and export list; each new call is public API for app authors.
- **Apps and the desktop** (the Desktop applications guide, at small-app
  scale): Files, Spreadsheet, Text Editor, the demo, and the desktop's menu
  view.
- **Build tooling and tests:** the Makefile, protogen's schemas, the gate's
  rules, the audit's harnesses, the reference cases and the smoke test.

`<D>` is `src/services/org.solibre.display`; `<C>` and `<W>` its
`display-core/` and `display-worker/`; `<K>` `src/libraries/org.solibre.toolkit`;
`<DS>` `src/services/org.solibre.desktop`; `<F>`, `<S>`, `<TE>` and `<DM>`
`src/applications/org.solibre.` `files`, `spreadsheet`, `text-editor` and
`demo`.

## Approach

**Each node carries its own setting; the worker passes it down the tree**
([0037](../../adr/0037-the-worker-passes-a-nodes-enabled-state-down-the-tree.md)).
`Widget::SetEnabled` sets the widget's root node; the controls' own
`SetEnabled` calls go, except `Select<T>`'s per-option one. A control whose
input node is not its root (`Switch`'s track, `SearchField`'s field) is
disabled through its root, so its text dims with it (R8). A node's own
setting is its `item.enabled` alone: the kinds' own `enabled` fields go
from app version 10. The worker's
scene tree states the rule once: a node's own setting, and whether it is
enabled in its window. Every worker reader of "enabled" (look, focus,
press, cursor, radio stop, disabled state) uses it. In the toolkit,
`NodeState::EnabledInWindow` is the one reader wherever it routes input or
asks for focus.

**New looks and behaviors are generic node properties** (ADR 0032; the
`node-kinds` rule stays at thirteen):

| Need | Property | Worker |
| --- | --- | --- |
| R1 to R10 | `item.enabled` | enabled-in-window; a disabled text's color |
| R15 to R20 | `set-text`'s `label-for` | the label's look and click follow its control |
| R21 to R24 | `item.selection-focus` | no ring while the node shows an inner selection |
| R27 | `item.overlay` `bottom-start` | out of flow, at the parent's bottom leading corner |
| R53 | `container`'s `border-edges` and `radius-corners` | a border on chosen edges, a radius on chosen corners |
| R52 | none | the focus ring drawn after its window's content, before overlaid nodes and the tooltip |
| R55 | `item.focus-ring` | no ring for a focused node whose setting is off |
| R44 | the `area-caret` message | the caret report, after each event and commit that changes it |
| R46 to R50 | `menu-item`'s `checkable` | the check gutter in every menu with one |

**The focus ring setting is `Widget`'s, sent on the node that takes
focus** (R55): `Widget::SetFocusRing` writes `item.focus-ring` on each of
the widget's focus nodes: its input node (`Switch`'s track, `SearchField`'s
field, else its root), and the inner nodes its own focus lands on, which
`RadioGroup` (options), `TabView` (tabs), `BreadcrumbBar` (segments) and
`SplitView` (divider) add as they make them, each taking the current
setting; never a node of a widget the app put inside. So one call serves
every focusable kind, as AppKit's
`focusRingType` sits on `NSView`. Unlike `item.enabled`, it is not passed
down the tree. The worker's ring test gains one condition: a focused node
draws its ring only while its `focus_ring` is on and it shows no inner
selection (R21); focus, Tab order and the scene tree's states never read
it. Not chosen: a call on each focusable class, which repeats one setter
on every focusable class and misses a widget an app composes.

**A disabled text dims whatever its color** (R6, R11): the worker resolves
`<color>.disabled` as today, and a text whose color has no such variant
(a token, `#rrggbb`, a role without one) takes `text.body.disabled`. So a
`Link`'s text dims through the theme too, and `Link` drops its own swap to
`text.secondary`. Only controls, what lies inside a control, and texts take
the disabled look through an ancestor; a box, surface or separator outside
any control keeps its colors (R10).

**A linked label acts in the worker** (R17): a press and release on a text
with a link, both enabled in the window, acts on the control as a click on
it would (focus; flip a switch or a box choice through the worker's own
flip, which answers `flipped` or `chosen`; a radio group gets its Tab stop
focused, its selection kept: a link naming a box that holds a radio
group's choices focuses the group's `RadioStop`, never a stop the box
inherits from above). So it works while the app is busy, exactly as
a click on the control. The toolkit owns the link's two ends and the
control's accessible name (R18, R19), and sends the link only while both are
in one window (R20).

**One `StatusBar` class, its style fixed at construction** (R26, R45).
`StatusBarStyle` is a value type with factories, as `SidebarMode` is:
`Short()` or `FullWidth(StatusBarSize)`, so a short bar can't be given a
size; a bar made without one is `FullWidth()`, small. A full-width bar is a box holding a row of bar widgets and a
message box; a message hides the row and shows its box (R32). A short bar
holds one text that shows its text or its message, with no row.
The short bar is `overlay`ed and `hidden` while it has nothing to show
(R28); its look sets R53's edges top and right and corner top-right, the
`Container` settings any app has. A full-width bar's look sets `align-self` stretch, so it spans its
parent whatever the parent aligns (R29), and its edge line is a
`Separator`, role `separator`. Not chosen: two classes, which would split the message and shown
logic a bar shares; a bar the app's window places, which ADR 0021 rules out.

**The caret report is the worker's, and costs the text's logarithm** (R44,
text-editor R45): the worker holds the text and the caret. `scene::TextRope`'s
nodes also sum their code points, their Line breaks and their CR LF pairs,
a break or pair split across a chunk join counted once there, so the line
count, the line of a byte, a line's start and a range's code points are
each one descent of the tree, as `ParagraphOf` is. `Breaks()` and the
paragraphs stay U+000A's, so layout is unchanged (ADR 0011). The toolkit
reads `Text()`'s line count, before the first report, from the same sums.
Not chosen: counting from each edit's replaced range, which a set text or
Super+A still makes a scan of the whole text.

**Check marks reuse the pop-up builder** (ADR 0027): an app's further menus,
the core's forward to the desktop and the desktop's menu windows carry each
item's `checkable` and `checked`, and the worker's one builder draws the
gutter for the desktop's menus and every pop-up. `checkable` is the one
flag that makes an item checkable; a `checked` item that isn't checkable
is refused (`scene/menus`).

**Overlap with app-framework** (which moves the document layer out of the
toolkit and reworks the app windows): this task touches, app-side, only
`<F>/files_window.cc` (`BuildStatusBar`, the status text's setter),
`<S>/sheet_window.{h,cc}` (`Build`, `ShowAddress`), `<TE>/text_document.{h,cc}`
(`Fill` and its constructor), `<TE>/run_text_editor.cc` (the `ViewMenu`,
the factory and `start`), and the new `<TE>/view_menu.{h,cc}` and `<TE>/core/status_texts`.
In the toolkit, `api/document.cc` is untouched, and `document.h` gains
only the documented close order (Toolkit), which moves with the header.
Rebase onto app-framework before the rebuild, and check these against its
windows (spec Constraints).

## Components

### Documents

- **Job:** R41, the glossary and records.
- **Interface:** each file of R41 with its `Now: toolkit-polish R<n>` lines;
  `docs/architecture/gui.md` naming app version 10 and worker version 9
  (`Now: toolkit-polish App interface`), its Layout bullet naming the overlay placement (`Now: toolkit-polish
  R27`); the scene-workers spec's `overlay` `bottom-start` stating its
  half-width cap;
  `docs/README.md` links this spec's folder and ADR 0037; `<D>/docs/`
  (the new fields, message, roles and `own-enabled`); the scene-workers
  spec's messages and Scene nodes (`item.enabled`, `selection-focus`,
  `overlay`, `label-for`, `area-caret`), the scene-workers spec's R6 (a
  full connection also keeps the newest `area-caret` of each text area,
  `Now: toolkit-polish R44`), toolkit-demo's R24 (`Now: toolkit-polish
  R21, R53, R55`), and the desktop spec's Menus look (the check gutter). The glossary's Focus indicator already names the
  ring setting (R55). The toolkit's `docs/reference.md` `DocumentController`
  row states the close order `document.h` documents (Toolkit).

### Schemas: `<D>/protocol/`

- **Job:** the spec's App interface.
- **Interface:** `app.kdl` version 10, rising in place, version 9's
  messages not kept (`kMinVersion` equals `kMaxVersion`, as now):

  | Change | Fields |
  | --- | --- |
  | `item` | gains `enabled` bool `default=#true` (the own setting), `selection-focus` bool, `focus-ring` bool `default=#true` (R55), `overlay` enum `overlay` (`none` 0, `bottom-start` 1) |
  | `set-button`, `set-field`, `set-text-area`, `set-switch`, `set-grid`, `set-choice`, `set-divider` | lose their `enabled` field (ADR 0037) |
  | `container` | gains `border-edges` and `radius-corners`, each u8 max 15 default 15, a bit per side or corner (top 1, right 2, bottom 4, left 8; top-left 1, top-right 2, bottom-right 4, bottom-left 8) |
  | `set-text` | gains `label-for` i32 (-1, or the control the text names) |
  | `menu-item` | gains `checkable` bool; `checked` now allowed in every menu, only on a checkable item |
  | `area-caret` 88 (worker) | `window`, `node`, `line`, `column`, `selected`, `lines` (u64; `line`, `column`, `lines` min 1) |

  `worker.kdl` version 9, rising in place: `menu-item` gains `checkable`
  and `checked`.
- **Entry points:** as now: the generated `protocol/app.h` and
  `protocol/worker.h`.

### Scene rules: `<D>/scene/`

- **Job:** the rules the toolkit refuses with and the worker rejects with;
  the shared line rule.
- **Interface:** `rules.h`: a `label-for` is no commit-time rule; the
  worker reads it at frame time, and one naming -1, a missing node, a
  `text` or itself leaves the label unlinked, as does a control removed
  later. Roles gain `menu-item-checkbox`. `menus.h`:
  `MenuItemSpec` gains `checkable`, the one flag that makes an item
  checkable; `CheckMenus` refuses `checked` on an item that isn't
  `checkable`, in any menu; `HasCheckGutter(items)`, true
  when any item is checkable, is the one statement of R48.
  `kept_messages.h`: `area-caret` the latest per (window, node), replacing
  any report the app has not read and taking over its one place in the
  outbox's queue; `DropCarets(window)` when the worker destroys a window
  and `DropCaret(window, node)` when a commit removes an area's node, so a
  stalled app holds one per live area, and the kind is capped at
  `kMaxKeptCarets` (`kMaxWindows` × `kMaxTextAreas`, `limits.h`), the
  oldest dropped when full. `text_lines.h` (new,
  pure): the mandatory breaks of the spec's Line (a CR LF one break), the
  one rule `text_rope` and the worker's `text_layout` use. `text_rope.h`:
  `Lines()`, `LineOf(byte)`, `LineStart(line)` and `CodePoints(start,
  end)`, a CR LF counting one, each O(log n) from the node sums, reading
  only the bytes beside its cut points.
- **Entry points:** as now, and `text_lines.h`.

### Drawing and themes: `<D>/drawing/`, `<D>/themes/`

- **Job:** R11 to R14, R22, the spec's Theme roles.
- **Interface:** `solibre.kdl` gains token `ink-disabled` (R11's values)
  and the spec's role
  table; `roles.h` lists each new role, and `theme`'s required roles gain
  them. `draw_list` is unchanged: R53's shapes are drawn with its existing
  `FillPolygon` (Scene worker core).
- **Entry points:** as now.

### Display core: `<C>/core/`

- **Job:** the forward of check marks to the desktop (R46).
- **Interface:** `workers` and `display_model` carry `checkable` and
  `checked` between the worker's `menu` and the desktop's `focused-menu`;
  `app_sessions` speaks worker version 9.
- **Entry points:** as now.

### Scene worker core: `<W>/core/`

- **Job:** the worker side of R1 to R6, R8 to R12, R16 to R18, R21 to R24,
  R27, R44, R46 to R50, R53, R55.
- **Depends on:** as now, and `scene/text_lines`.
- **Interface:**
  - `scene_tree`: `Item` gains `enabled`, `selection_focus`, `focus_ring`,
    `overlay`;
    `TextProps` gains `label_for`. `ParseContainer` decodes
    `radius-corners` and `border-edges` once, the worker's one reader of
    their bits, into named flags (`BoxCorners`, `BoxEdges`) that `frame`
    and `box_shape` read. `OwnEnabled(const Node &)` (the item's
    flag) and `IsEnabledIn(tree, id)` (own, and every node
    above); `LinkedControl(tree, text)`, the control a label names, if it
    is there and is not a `text`. Each text's `label_for` is the one
    statement of the labelled-by relation (R18); no reader of it beyond
    `LinkedControl` comes before the screen-reader API. The choice-press
    and divider tests use `IsEnabledIn`.
  - `frame`: `ResolvedNode::enabled` is enabled in the window, from the
    node's own setting and its parent's resolved value. A node's look is
    disabled when the innermost control it is or lies in is disabled, or it
    is a text that is disabled or names a disabled control; a disabled
    text's color falls back to `text.body.disabled`. `RadioStop` skips
    options disabled in the window, reading their resolved `enabled`. A
    container's corners and edges pass to its drawing on its
    `ResolvedNode`.
    The focused node's ring is emitted after every other node of its
    window but before each `overlay` node with its children and before the
    tooltip, clipped only by the focused node's clipping ancestors (R52).
    No ring for a focused node whose `focus_ring` is off (R55), nor for
    one with `selection_focus` that shows an inner selection (a grid of at least one
    row and column); a grid's outline is `grid.selection` while it has
    focus, `grid.selection.inactive` otherwise.
  - `box_shape` (new, pure): a box's fill outline and border polygons from
    its rect, radius, corners and edges (R53): a corner that is off is
    square, a border follows a rounded corner's arc only when both its
    edges are on, and the ring's outline takes the radius plus 2 only at
    rounded corners. `scene_draw`'s box and ring drawing fill them through
    `draw_list`'s `FillPolygon`, keeping today's rounded-rectangle path
    when every corner and edge is on.
  - `layout`: an `overlay` `bottom-start` child takes no room in its
    parent's flow, sizes to its content up to half its parent's box width
    (a stated part of `bottom-start`, Documents), sits with its bottom leading corner on its parent's, and is placed, so
    drawn and hit, after its siblings.
  - `interaction`: a press and release on a text whose linked control and
    itself are enabled acts on the control (Approach), a radio group's box
    through its options' `RadioStop`; a press inside an
    overlaid node reaches nothing beneath it (R27).
  - `area_caret` (new, pure): `CaretOf(rope, caret, anchor)` gives the
    line, column, selected length and line count by R44's units, from the
    rope's sums alone (Approach). After each input event and at the end of
    each commit (`worker`'s `Commit`, after `OnCommit`), `window_scene`
    keeps an `area-caret` in `scene/kept_messages` for each area whose
    caret, anchor or text serial changed since its last report; each kept
    caret holds one place in the outbox's queue, which the report replacing
    it takes over, so the order against text-steps is kept.
  - `pop_up_menu`: the gutter when `HasCheckGutter`; a checkable item's
    button node has role `menu-item-checkbox` and holds the item's
    `checked` in the worker's tree (R50), off the wire.
  - `text_layout`: its break test is `scene/text_lines`'.
  - `window_scene`, `worker`, `app_role`: their own-enabled copies go to
    `IsEnabledIn`; menu items carry `checkable`.
- **Entry points:** as now: each header in `<W>/core/`.

### Toolkit: `<K>/`

- **Job:** every row of the spec's Toolkit API; R1 to R4, R6, R15 to R20,
  R21's property, R25 to R33, R42, R44 to R47, R55.
- **Depends on:** as now (the rope's new sums come with `scene/text_rope`).
- **Interface, public:**
  - `widget.h`: `SetEnabled(bool)` (the own setting, `std::expected<void,
    Error>`), `IsEnabled()`, `IsEnabledInWindow()`; `SetFocusRing(bool)`,
    `std::expected<void, Error>`, and `HasFocusRing()`, the setting, `true`
    by default (R55). `Select<T>` keeps
    `SetEnabled(index, enabled)` and brings the base's in with `using`.
  - `label.h`: `SetFor(Widget &control)`, `std::expected<void, Error>`,
    `kOutOfRange` for a `Label`; `ClearFor()`.
  - `types.h`: `Corners {top_left, top_right, bottom_right, bottom_left}`
    and `Edges {top, right, bottom, left}`, aggregates of `bool`, each
    `true` by default. `container.h`: `SetCorners(Corners)`,
    `SetBorderEdges(Edges)`, `std::expected<void, Error>`, beside
    `SetRadius` and `SetBorder` (R53).
  - `status_bar.h`: `StatusBarStyle` (`StatusBarSize {kSmall, kLarge}` is in
    `types.h`)
    (`Short()`, `FullWidth(StatusBarSize = kSmall)`, `IsFullWidth()`,
    `Size()`); `StatusBar(Application &, StatusBarStyle = FullWidth())`;
    `Style()`, the style it was made with;
    `Add`, `Insert`, `Remove` templates and `Clear()` as `Toolbar`'s, each
    template refusing a short bar first; `SetShown(bool)`, `IsShown()`;
    `SetText`, `SetEdgeLine`, `ShowMessage`, `ClearMessage`.
  - `text_area.h`: `TextAreaCaret {line, column, selected, lines}`
    (`std::size_t`); `Caret()`, the worker's last report, or before the
    first line 1, column 1, nothing selected and `Text()`'s line count;
    `OnCaretChanged(handler(const TextAreaCaret &))`, called only when a
    report differs from the last. Its documentation says the worker
    reports after every key, pointer move of the caret, edit and
    `SetText`, so an app follows `OnCaretChanged` alone, with no
    follower of its own for edits.
  - `menu.h`: `MenuItem::SetChecked(bool)`, `IsChecked()`. `types.h`:
    `MenuItemInfo` gains `std::optional<bool> checked`, none for an item
    that isn't checkable (ADR 0023). `pop_up_menu.h`: `SetChecked` now
    makes the entry checkable.
  - `document.h`, documentation only: `DocumentController` destroys a
    document in the same turn its window closes, however it closes, and
    before that window is destroyed; one whose `Show` is refused goes in
    the same turn. When the app closes a document window itself, the
    document is destroyed before `Close` returns, so the app must not
    touch the document after that call. Text Editor's `Follower` rests on
    this (Apps). The app-framework vibe moves `document.h` to
    `<solibre/app-framework/document.h>`; this comment and its
    `toolkit-api` case move with it on rebase.
- **Interface, inside:**
  - `core/node_state`: `Properties` gains `label_for`, and its
    `item.enabled` is the own setting's one copy; `NodeState` gains
    `OwnEnabled()`, the toolkit's one reader of that copy, which
    `Widget::IsEnabled` calls, and
    `EnabledInWindow()` (its parent chain, as `InHiddenBox`), the
    toolkit's one reader of enabled-in-window for input routing and focus
    requests (`window_model`'s `EmitRequests`, `select`, `window`,
    `link`), its linked
    labels in link order, and the link's upkeep on both ends: either end's
    destruction ends it (R19).
  - `core/widget_node`: `InputNode()` (renamed from `LabelTarget()`), the
    node that takes the widget's input and focus (`Switch`'s track,
    `SearchField`'s field, else the root), read by links and the focus
    ring; `FocusNodes()`, the input node and the inner nodes added with
    `AddFocusNode` (R55's), each given the widget's ring setting as it is
    added.
  - `core/sides` (new, pure): `CornerBits(Corners)` and `EdgeBits(Edges)`,
    the toolkit's one statement of the wire's bit layout.
  - `core/edits`: `SetLabelFor`, `SetSelectionFocus`, `SetFocusRing` (on
    each of `FocusNodes()`), `SetOverlay`,
    `SetCorners`, `SetBorderEdges`, which write `Properties`' container
    part through `core/sides`.
  - `core/window_model`: writes the own setting into each message's
    `item.enabled`; sends a focus request only for a node enabled in its
    window; sends `label-for` while both
    ends are in its window, else -1; gives a control with no custom label
    its linked labels' texts joined by a space, cut at a code point
    boundary as `LabelFor` cuts (R18), and re-sends it when a
    linked label's text or the link changes.
  - `core/dispatch`, `core/widget_node`: `area-caret` to its text area.
  - `core/menu_model`, `core/pop_up_items`, `core/desktop_events`: each
    item's `checked`, none until first set; `checkable` on the wire.
  - `core/looks`: the two bar looks and their sizes (spec Status bar
    looks): the full-width one with `align-self` stretch, the short one
    with its chosen edges and corner, built as `Corners` and `Edges` values
    and encoded through `core/sides`; a vertical `Separator` in a bar row
    stretches to the row's height.
  - `api/`: `widget` (the settings; `IsEnabled` through `OwnEnabled`);
    `Switch` and `SearchField` set their input node; `radio_group`,
    `tab_view`, `breadcrumb_bar` and `split_view` add their inner focus
    nodes; `label`;
    `status_bar`; `text_area`; `menu`; `grid` sets `selection_focus`;
    `stack_sidebar` grows its search field in full mode (R25); `link`
    checks `IsEnabledInWindow` and drops its color swap; `select`'s and
    `window`'s key takers act only for a node enabled in its window.
- **Entry points:** each public header; its tests also the `core/` headers
  named above.

### Desktop: `<DS>/`

- **Job:** R46, R48 in the menu bar's menus.
- **Interface:** `core/menu_content`'s `Item` gains `std::optional<bool>
  checked`; `desktop_views`' `MenusOf` copies it; `menu_view` calls
  `SetChecked` for each item that has one.
- **Entry points:** as now.

### Apps: `<F>/`, `<S>/`, `<TE>/`

- **Job:** R34 to R36, R43, R56.
- **Interface:**
  - Files: `BuildStatusBar` makes a small full-width bar holding one
    growing centered `Label`, which takes the status text.
  - Spreadsheet: `Build` ends the column in a small full-width bar holding
    one `Label`; `ShowAddress` sets it with the toolbar's box.
  - Text Editor: `core/status_texts` (new, pure) words R36's first three
    texts. `view_menu` (new): `ViewMenu`, made in `RunTextEditor` before
    the controller, so the factory captures it and it outlives every
    document, owns the shown flag and its followers. Its `AddMenu()`,
    called in `start` once `controller.Start()` returns, adds the `View`
    menu after `Edit` with its `Status Bar` item, and a pick sets each
    follower's bar; its destructor clears the item's handler.
    `Follow(StatusBar &)` returns a move-only `ViewMenu::Follower` that
    leaves on destruction, so no call pairs with it by hand.
    `TextDocument` takes the `ViewMenu &`, turns its text area's ring off
    when it makes it (R56), builds R36's bar in `Fill`
    with the current flag, follows `OnCaretChanged` alone, and holds its
    `Follower` as a member, made once `Fill` has wholly succeeded, so a
    document whose `Fill` failed holds none. The `Follower`
    goes with the document, and the bar with the window: `document.h`
    promises the document is destroyed in the turn its window closes,
    however it closes, before the window is (Toolkit), so no pick reaches
    a gone bar.
- **Entry points:** as now; `view_menu.h` and `core/status_texts.h` for
  `<TE>`'s other files and tests.

### Demo: `<DM>/`

- **Job:** R37 to R40, R51, R54, R57.
- **Interface:** `pages/text_page` (R57), `pages/layout_page` (R54), `pages/controls_page` (R37, R38), `pages/behavior_page`
  (R39's two sections), `pages/window_parts_page` (R40's two sections,
  R51's caption), `run_demo` (the `View` menu after `Edit`), `core/pages`
  (the sections table).
- **Entry points:** as now.

### Build: the Makefile

- **Job:** the new sources: `scene/text_lines.cc` in every build that
  compiles the scene rules, `<W>/core/area_caret.cc`, `<TE>/view_menu.cc`
  and `<TE>/core/status_texts.cc`; `update-references` runs the new cases.

### Smoke test: `scripts/on-audit/boot-smoke/display-screendumps.sh`

- **Job:** Q2's journeys and the references the bars change.
- **Interface:** every reference showing a status bar is retaken (2 units
  shorter, Files centered, Spreadsheet's new bar, Text Editor's texts), and
  every demo reference of the changed pages; rows for the demo's View menu
  and Text Editor's `Status Bar` item. A builder who finds another
  reference changed names it, with its cause, in a change log row.

## Boundary types

- **App to worker:** `item.enabled` becomes `OwnEnabled`; `label-for`
  becomes `TextProps::label_for`, resolved at frame time; `selection-focus`,
  `focus-ring` and `overlay` stay on the node's `Item`;
  `checkable` and `checked` become `MenuItemSpec`.
- **Worker to toolkit:** `area-caret` becomes a `TextAreaCaret`.
- **Core to desktop:** `focused-menu` items become `MenuItemInfo`, whose
  `checked` is none when not checkable, then the desktop's `Item`.
- **Toolkit:** `Properties::enabled` is the own setting's one copy;
  `label_for` a `const NodeState *` until the sender turns it into an id.

## Flows

- **A container disabled** (R1 to R5, R10): `Widget::SetEnabled(false)` →
  one record → the worker's frame resolves the subtree disabled → controls
  and texts draw their disabled looks, focus leaves a focused control
  inside (R3), Tab skips them, presses on them are dropped; enabling it
  gives each node back its own setting (R4).
- **A linked label clicked** (R17): press and release on the text → the
  worker finds the control, both enabled → focus it, flip a switch or box
  choice (`flipped`, `chosen` → `OnFlipped`, `OnToggled`), or focus a radio
  group's stop.
- **A control disabled with a linked label** (R16): one record → the label
  resolves disabled from its link in the same frame.
- **A grid focused** (R21, R22): the worker draws its outline in
  `grid.selection` and no ring; focus elsewhere → `grid.selection.inactive`.
- **A status bar message** (R32): `ShowMessage` → the row hidden, the
  message box shown → the timer ends it → the row comes back.
- **Text Editor's caret** (R36, R44): a key moves the caret, or a commit
  sets the text → `area-caret` kept, the latest per area → `TextArea` →
  `OnCaretChanged` → the bar's labels.
- **Text Editor's View menu** (R43): `RunTextEditor` makes the `ViewMenu`,
  then the controller; `start` runs `controller.Start()` (File, Edit, the
  first document's bar following the `ViewMenu`), then `AddMenu()`.
  `Status Bar` picked → `ViewMenu` flips its flag and the mark →
  `SetShown` on every follower's bar.
- **A menu bar item checked** (R46): `MenuItem::SetChecked` → `set-menu`
  → the worker's menus → the core → the desktop's `focused-menu` →
  `MenuView` → `PopUpMenu::SetChecked` → the worker builds the gutter.

## State and concurrency

One thread per program, as now. The toolkit owns each node's own setting,
each link (both ends, in its node states), each bar's style, shown setting
and message, each text area's last report, and each menu item's mark. The
worker owns what it works out from them each frame (enabled in the window,
a label's look, the overlay's place) and the caret report it last sent per
area. Text Editor's `ViewMenu` owns the shown flag; made before the
controller, it outlives every document, whose `Follower` leaves it when
the document goes, in the same turn as its window closes.

## Errors

- **Worker:** a `label-for` naming no linkable control leaves its label
  unlinked, never an error (Scene rules). A `checked` menu item that isn't
  `checkable` is a protocol error at the commit.
- **Toolkit:** `Error::kOutOfRange` for R15's, R30's and R33's refusals,
  each changing nothing and sending nothing; the other new calls fail only
  as every setter does (a full transaction).
- **Apps:** the apps and the demo drop the refusals their fixed values
  can't meet (`Ignore`), as today.

## Dependencies

None new. Guides: the brief's; KDL has none.

## Testing

- **`toolkit-core`:** the link's upkeep (each end destroyed or moved out of
  the window, the label order, the joined name), `EnabledInWindow`, the
  menu model's `checked`.
- **`toolkit-api`:** each refusal before sending; R4's kept own settings;
  the bar's hide and show rules for each style; a bar made with no style
  full-width and small (R26); R53's settings sent as
  their bits, all on by default; `SetFocusRing` sent on a `Switch`'s track,
  a `SearchField`'s field and every option of a `RadioGroup`, one added
  after the call included, and not on a widget the app put in a
  `TabView`, on by default; `Caret()` before the first
  report; a key taker in a disabled container taking nothing;
  `document.h`'s close order, with `documents_rig`: for a window closed by
  its close button and one closed by the display, the document is
  destroyed in that turn and before its window, and a document whose
  `Show` is refused with No memory is destroyed in that turn, before the
  alert is answered.
- **Scene rules:** the rope's new sums and queries against a plain scan,
  after random edits, with breaks and CR LF pairs split across chunk joins,
  and under failing allocations.
- **`worker-core`:** `IsEnabledIn` and the resolved frame (R2 to R5, R10),
  the label's look and click for each kind of control, a radio group's
  included (R16, R17), `LinkedControl` for a missing, `text` and removed
  control (R18), R21 to R23 (R23 on a tree built with a zero-row
  grid), R55's node with its ring off still taking focus by Tab and click
  and drawing no ring, its children's rings unchanged, the overlay's layout and press, `area_caret`'s units (tabs, CR
  LF, a combining mark, a final break, an empty text), its send after an
  event and after a commit with no input, and one kept report per area
  while the app is stalled across several text-steps, and, while it is
  stalled across windows with text areas made and destroyed several
  times, one per live area and never more than `kMaxKeptCarets`;
  `box_shape`'s polygons; the gutter and a
  checkable item's role and checked state (R50). The report reads the
  same bytes for the same caret moves, edits and Super+A in a 1 MiB and a
  128 MiB text (text-editor R45).
- **`worker-render`:** reference cases for Q1's looks in both variants,
  R52's among them: a focused field whose later sibling overlaps its ring,
  one in a scroll view clipping it, and a tooltip and the short bar each
  drawn over a ring; R53's border with one edge on at a rounded corner,
  and a ring square at a corner that is off;
  R55's focused text area and grid, each with its ring off.
- **Demo:** `demo-render` for the changed pages.
- **Desktop:** `MenusOf` and `MenuView` with checked items.
- **Text Editor:** `status_texts`; `ViewMenu` with two documents, and a
  pick after one document's window was closed by the display rather than
  by the app, finding that document gone and setting only the other's bar.
- **Audit:** version 10 seeds (app) and 9 (worker) and harness cases for
  each new or changed message; the smoke test (Q2).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Toolkit (`widget.h`, `node_state`, `window_model`), Schemas |
| R2 | Scene worker core (`scene_tree`, `frame`, `interaction`), Toolkit (`window`, `select`, `link`) |
| R3 | Scene worker core (`frame`, focus) |
| R4 | Toolkit (`node_state`), Scene worker core (`scene_tree`) |
| R5 | Scene worker core (`scene_tree`, `frame`) |
| R6, R7 | Scene worker core (`frame`), Drawing and themes |
| R8, R9 | Toolkit (`api/` setters), Scene worker core (`frame`), Drawing and themes |
| R10 | Scene worker core (`frame`) |
| R11, R12, R13, R14 | Drawing and themes, Toolkit (`link`) |
| R15 | Toolkit (`label.h`, `node_state`) |
| R16 | Scene worker core (`frame`, `scene_tree`), Schemas, Scene rules |
| R17 | Scene worker core (`interaction`) |
| R18 | Toolkit (`window_model`), Scene worker core (`scene_tree` `label_for`, `LinkedControl`), Schemas (`label-for`) |
| R19, R20 | Toolkit (`node_state`, `window_model`) |
| R21, R22, R23, R24 | Scene worker core (`frame`), Toolkit (`grid`), Drawing and themes, Schemas |
| R25 | Toolkit (`stack_sidebar`) |
| R26, R28 to R33, R42, R45 | Toolkit (`status_bar.h`, `looks`) |
| R27 | Toolkit (`status_bar`, `looks`), Scene worker core (`layout`, `interaction`), Schemas (`overlay`); its look through R53 |
| R34 | Apps (Files) |
| R35 | Apps (Spreadsheet) |
| R36 | Apps (Text Editor `text_document`, `status_texts`) |
| R37, R38, R39, R40 | Demo |
| R41 | Documents |
| R43 | Apps (Text Editor `view_menu`) |
| R44 | Scene worker core (`area_caret`, `window_scene`), Scene rules (`text_rope`, `text_lines`), Toolkit (`text_area.h`), Schemas |
| R46 | Toolkit (`menu.h`, `menu_model`), Scene rules (`menus.h`), Display core, Desktop, Schemas |
| R47 | Toolkit (`pop_up_items`) |
| R48, R49 | Scene worker core (`pop_up_menu`), Scene rules (`HasCheckGutter`) |
| R50 | Scene worker core (`pop_up_menu`, `scene_tree`), Scene rules (roles) |
| R51 | Demo (`run_demo`, `window_parts_page`) |
| R52 | Scene worker core (`frame`) |
| R53 | Toolkit (`container.h`, `types.h`, `sides`, `edits`, `looks`), Schemas (`container`), Scene worker core (`scene_tree`, `frame`, `box_shape`, `scene_draw`) |
| R54 | Demo (`layout_page`) |
| R55 | Toolkit (`widget.h`, `widget_node`, `edits`, `window_model`, `radio_group`, `tab_view`, `breadcrumb_bar`, `split_view`), Schemas (`item.focus-ring`), Scene worker core (`scene_tree`, `frame`) |
| R56 | Apps (Text Editor `text_document`) |
| R57 | Demo (`text_page`) |
| Q1 | Testing (`worker-render`, `demo-render`) |
| Q2 | Smoke test |

## Boundary rules

Each is a `check-lines.sh` rule run by `gate.bash`, with a breach patch in
`scripts/breaches/` that it refuses, landing in the first batch before the
code it covers; the earlier rules stand, `node-kinds` among them.

- **One reader of a node's own setting** (`own-enabled`, new, ADR 0037): in
  `<W>/core/`, outside `scene_tree.cc`, no line reads the item's own
  setting, written `.item.enabled` or `->item.enabled` (a menu record named
  `item`, as in `pop_up_menu.cc`, is out of its scope).
  Breach: a worker core file reading `node.item.enabled`. The first batch moves
  `EnabledOf` and `window_scene`'s own-enabled test into `scene_tree`.
- **One toolkit reader for input** (`toolkit-own-enabled`, new, ADR 0037):
  in `<K>/core/` and `<K>/api/`, outside `node_state.{h,cc}`, `edits.cc`
  and `window_model.cc`, no line reads `Properties`' item part's
  `enabled`, written `.item.enabled` or `->item.enabled` (a menu record
  named `item`, as in `menu_model.cc`, is out of its scope); readers call
  `NodeState::OwnEnabled()` and `EnabledInWindow()`.
  Breach: `api/select.cc` testing `Props().item.enabled`.
- **One disabled color** (`disabled-color`, new, R11): no C++ line holds
  both a name with "disabled" in it and a color literal, as `focus-color`
  checks for focus. Breach: `constexpr Colour kDisabledInk{0x8a, 0x93,
  0xa3, 0xff};` in `frame.cc`.
- **Public headers are self-contained** (`toolkit-public-include`): over
  the changed headers. Breach: `"core/node_state.h"` in `status_bar.h`.
- **Text Editor's core is pure** (`app-include`): `<TE>/core/` names
  standard headers and its own. Breach: `<solibre/toolkit/label.h>` in
  `core/status_texts.cc`.
- **The scene is pure** (`scene-include`): over `scene/text_lines`.
  Breach: `"display-worker/core/unicode.h"` in `scene/text_lines.cc`.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-24 | Protocol | Spike: versions rise in place (app 10, worker 9); the earlier messages are not kept as a set | see the spec's change log, App interface |
| 2026-12-24 | Text area caret | Spike: reports go through the outbox's "keeps" set, once per event, so a frame's changes may come as one message | the outbox already coalesces the latest message of a node |
| 2026-12-24 | Scene rules, Errors, Boundary types | Spike: `label-for` is read at frame time, no commit-time rule; a label naming no linkable control is unlinked | see the spec's change log, App interface (`label-for`); spike-1 architecture-reviewer 1 |
| 2026-12-24 | Schemas, Approach, Testing | The body now says versions rise in place, matching the row above | spike-1 architecture-reviewer 1 |
| 2026-12-24 | Text area caret, Scene rules, Flows, Testing | The report is kept in `scene/kept_messages`, the latest per area, never in the outbox's queue, and is also made at the end of each commit; the row above's "outbox's keeps set" is replaced | spike-1 resource-leak-reviewer 1: text-steps fenced the queue, so caret entries grew without bound; bug-reviewer 2: a `SetText` with no input after it was never reported |
| 2026-12-24 | Toolkit (`text_area.h`) | `Caret()` is the last report; the worker reports after every edit and set; apps follow `OnCaretChanged` alone | spike-1 architecture-reviewer 4, spec-reviewer 15 |
| 2026-12-24 | Schemas, Scene worker core, Toolkit, ADR 0037 | The kinds' own `enabled` fields go; `item.enabled` is the one own setting on the wire and in `Properties`; menus' `checkable` is the one checkable flag, a `checked` item without it refused | spike-1 architecture-reviewer 2, project-docs-reviewer 3: with no earlier version kept, the duplicates had no reason left and could drift |
| 2026-12-24 | Approach, Toolkit, Boundary rules | `NodeState::EnabledInWindow` is the toolkit's one reader for input and focus requests, `EmitRequests` among them, kept by the new `toolkit-own-enabled` rule | spike-1 architecture-reviewer 5 |
| 2026-12-24 | Scene worker core (`scene_tree`, `pop_up_menu`), Traceability | `LinkedLabels` goes; R5, R18's link and R50's checked state are held in the worker's tree, as the spec now says | spike-1 architecture-reviewer 3, spec-reviewer 9, bug-reviewer 6 |
| 2026-12-24 | Approach, Scene worker core (`interaction`), Testing | A label linked to a radio group focuses the group's `RadioStop`, never a stop its box inherits | spike-1 bug-reviewer 1 |
| 2026-12-24 | Schemas, Drawing and themes, Approach, Toolkit (`looks`) | `container` gains `border-edges` and `radius-corners`, drawn by `draw_list`, for the short bar's look; the full-width bar sets `align-self` stretch and its edge line is role `separator` | spike-1 spec-reviewer 6 and 7, user-1, user-3 |
| 2026-12-24 | Apps (Text Editor), Flows, State | `ViewMenu::Follow` returns a move-only `Follower`, made once `Fill` succeeds and dropped when the window closes; the entry point is `AddMenu()`; the edit follower goes | spike-1 bug-reviewer 3 (a pick after a refused fill used a freed bar), architecture-reviewer 4 and 6 |
| 2026-12-24 | Toolkit (`status_bar.h`) | `Style()` listed | spike-1 spec-reviewer 17 |
| 2026-12-24 | Toolkit (`types.h`, `container.h`, `edits`), Approach, Demo, Testing, Traceability | `Corners`, `Edges`, `Container::SetCorners` and `SetBorderEdges` are public (R53); the short bar's look uses them; `layout_page` shows them (R54) | the user's answer, 2026-12-24 |
| 2026-12-24 | Scene worker core (`frame`), Testing, Traceability | The focus ring is emitted after its window's other nodes, clipped only by clipping ancestors (R52); no bar fill covers it | spike-1 user-4 |
| 2026-12-24 | Scene worker core (`frame`), Testing, Traceability | The ring is emitted before `overlay` nodes and the tooltip (R52); a border follows a rounded corner's arc only when both its edges are on (R53) | spec-4 spec-reviewer 1 and 3 |
| 2026-12-24 | Schemas, Scene worker core, Apps (Text Editor), Scene rules | Spike-2 findings: `set-divider`'s `enabled` was the draggable flag, so it is `item.enabled` too; `scene/kept_messages` keeps a caret as `kAreaCaret`, replacing the area's one and moving it to the end, with the outbox dropping the matching queue place; `Document` has no window-closed hook, so the `Follower` is a member of the document, dropped with it in the controller's same `Apply` as its window; a box's link target is found from its radio children's `tab_stop` | spike-2 build |
| 2026-12-24 | Approach, Schemas, Scene worker core (`scene_tree`, `frame`), Toolkit (`widget.h`, `edits`), Apps (Text Editor), Demo, Boundary types, Testing, Traceability, Documents | `Widget::SetFocusRing` and `HasFocusRing` (R55), sent as `item.focus-ring` on the label target, not passed down; the worker skips the ring while it is off; Text Editor's area turns it off (R56); `text_page` shows both (R57) | the user's answer, 2026-12-24 (option B of research/focus-ring-on-text-areas.md) |
| 2026-12-24 | Approach, Toolkit (`widget_node`, `edits`, `api/`), Testing, Traceability | `SetFocusRing` writes on each of the widget's `FocusNodes()`: its input node and the inner nodes `RadioGroup`, `TabView`, `BreadcrumbBar` and `SplitView` add, a later one taking the current setting; `LabelTarget()` is renamed `InputNode()`, read by links and the ring | spike-2 spec-reviewer 2 (a `RadioGroup`'s call changed nothing), architecture-reviewer 4 |
| 2026-12-24 | Drawing and themes, Scene worker core (`scene_tree`, `frame`, `box_shape`), Testing, Traceability | R53's shapes are made by the new pure `box_shape` and drawn by `scene_draw` through `FillPolygon`; `draw_list` is unchanged; the ring is square at a corner that is off; `scene_tree` decodes the bits once into named flags | spike-2 spec-reviewer 4, architecture-reviewer 1 and 2, project-docs-reviewer 1: the spike drew them in the worker, and the bit layout was restated in five files |
| 2026-12-24 | Toolkit (`sides`, `edits`, `looks`) | `core/sides` is the toolkit's one encoder of `Corners` and `Edges` into the wire's bits | spike-2 architecture-reviewer 2 |
| 2026-12-24 | Scene rules (`kept_messages`), Scene worker core (`area_caret`), Testing | A kept caret holds one queue place, which its replacement takes over; a window's carets go when it is destroyed and an area's when its node is removed; the kind is capped at `kMaxKeptCarets` | spike-2 architecture-reviewer 1, resource-leak-reviewer 1: carets for closed windows and removed areas grew without bound |
| 2026-12-24 | Apps (Text Editor), State, Testing | The `Follower` is a document member, dropped with the document, which the controller drops in the same `Apply` as its window closes, however it closes; the Testing case is a window closed by the display | spike-2 architecture-reviewer 1, resource-leak-reviewer 2: `Document` has no window-closed hook, and the old test named an unreachable state |
| 2026-12-24 | Toolkit (`node_state`, `widget`), Boundary rules | `NodeState::OwnEnabled()` named, `Widget::IsEnabled` calls it; `toolkit-own-enabled` matches only `.item.enabled` and `->item.enabled` outside `node_state`, `edits` and `window_model` | spike-2 architecture-reviewer 3: the rule caught menu records and the public reader |
| 2026-12-24 | Documents | scene-workers R6 and toolkit-demo R24 gain `Now:` lines | design-3 and spike-2 project-docs-reviewer 1 |
| 2026-12-24 | Approach, Documents, Toolkit (`document.h`), Apps (Text Editor), Testing | `document.h` and the toolkit's reference promise a document is destroyed in the turn its window closes, before the window, one whose `Show` is refused in the same turn; a `toolkit-api` case pins it | design-4 architecture-reviewer 1: the `Follower`'s safety rested on an undocumented controller internal |
| 2026-12-24 | Toolkit (`document.h`), Apps (Text Editor), Testing | The `document.h` promise has no exception: the refused read's or fill's kept document never existed; the Testing case is a refused `Show` destroyed in its turn, before the alert is answered; the comment and its case move to `<solibre/app-framework/document.h>` on rebase | design-5 architecture-reviewer 1: the controller drops a refused document in the same `Apply` |
| 2026-12-24 | Toolkit (`document.h`) | The promise adds that an app closing its own document window has the document destroyed before `Close` returns, so it must not touch the document after | design-5 architecture-reviewer 2: a document method closing its own window would run on a freed `this` |
| 2026-12-26 | Toolkit (`document.h`), Testing | Built in `<solibre/app-framework/document.h>` and its reference row, as the app-framework move left them; the case is in the app-framework's `test_documents.cc` over `documents_rig`, whose fake document gains an `on_destroyed` hook; the display's close is the close button's `Close` message, the only close the display sends | build batch 6, entry 6.4 |
| 2026-12-24 | Boundary rules | `own-enabled` matches `.item.enabled` and `->item.enabled` only, as `toolkit-own-enabled` does; `disabled-color`'s literal also matches a brace list of bytes, `{0x8a, ...` | build batch 1: the worker's menu records are named `item` and the first pattern caught them; `Colour kDisabledInk{0x8a, ...` held no six-digit literal | design-5 architecture-reviewer 2: a document method closing its own window would run on a freed `this` |
| 2026-12-24 | Approach, Toolkit (`status_bar.h`), Testing | `StatusBar`'s default style is `FullWidth()`, small; `Short()` is the opt-in; a `toolkit-api` case pins the default | the user's answer, 2026-12-24 (spec R26) |
| 2026-12-25 | Approach, Boundary rules, Components | The enabled-state ADR is 0037, not 0034: the app framework took 0034 to 0036 while this task was built | the numbers clashed on merge; ADR links and comments follow |
| 2026-12-26 | Approach | Only a full-width bar holds a row and a message box; a short bar holds one text that shows its text or message | rebuild-1 architecture-reviewer 1: the code is simpler than the paragraph said |
| 2026-12-26 | `pop_up_menu` | `PopUpMenu` holds each checkable item's `checked` in a map keyed by the button's node, beside the tree, until the screen-reader API needs it on the node | rebuild-4 architecture-reviewer 1: the map is the cheaper place today; moving it onto the node is deferred |
| 2026-12-26 | Toolkit (`status_bar.h`) | The Toolkit row names `StatusBarSize` as declared in `types.h`, where build 3d8685d5 put it | rebuild-3 spec-reviewer 2 |