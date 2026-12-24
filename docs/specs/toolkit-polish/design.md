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
([0034](../../adr/0034-the-worker-passes-a-nodes-enabled-state-down-the-tree.md)).
`Widget::SetEnabled` sets the widget's root node; the controls' own
`SetEnabled` calls go, except `Select<T>`'s per-option one. A control whose
input node is not its root (`Switch`'s track, `SearchField`'s field) is
disabled through its root, so its text dims with it (R8). The worker's
scene tree states the rule once: a node's own setting, and whether it is
enabled in its window. Every worker reader of "enabled" (look, focus,
press, cursor, radio stop, accessibility state) uses it.

**New looks and behaviors are generic node properties** (ADR 0032; the
`node-kinds` rule stays at thirteen):

| Need | Property | Worker |
| --- | --- | --- |
| R1 to R10 | `item.enabled` | enabled-in-window; a disabled text's color |
| R15 to R20 | `set-text`'s `label-for` | the label's look and click follow its control |
| R21 to R24 | `item.selection-focus` | no ring while the node shows an inner selection |
| R27 | `item.overlay` `bottom-start` | out of flow, at the parent's bottom leading corner |
| R44 | the `area-caret` message | the caret report, at most once per frame |
| R46 to R50 | `menu-item`'s `checkable` | the check gutter in every menu with one |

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
focused, its selection kept). So it works while the app is busy, exactly as
a click on the control. The toolkit owns the link's two ends and the
control's accessible name (R18, R19), and sends the link only while both are
in one window (R20).

**One `StatusBar` class, its style fixed at construction** (R26, R45).
`StatusBarStyle` is a value type with factories, as `SidebarMode` is:
`Short()` or `FullWidth(StatusBarSize)`, so a short bar can't be given a
size. Both styles are a box holding a row of bar widgets (empty for a short
bar) and a message box; a message hides the row and shows its box (R32).
The short bar is `overlay`ed and `hidden` while it has nothing to show
(R28). Not chosen: two classes, which would split the message and shown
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
gutter for the desktop's menus and every pop-up.

**Overlap with app-framework** (which moves the document layer out of the
toolkit and reworks the app windows): this task touches, app-side, only
`<F>/files_window.cc` (`BuildStatusBar`, the status text's setter),
`<S>/sheet_window.{h,cc}` (`Build`, `ShowAddress`), `<TE>/text_document.{h,cc}`
(`Fill` and its constructor), `<TE>/run_text_editor.cc` (the `ViewMenu`,
the factory and `start`), and the new `<TE>/view_menu.{h,cc}` and `<TE>/core/status_texts`.
In the toolkit, `api/document.cc` is untouched. Rebase onto app-framework
before the rebuild, and check these against its windows (spec Constraints).

## Components

### Documents

- **Job:** R41, the glossary and records.
- **Interface:** each file of R41 with its `Now: toolkit-polish R<n>` lines;
  `docs/architecture/gui.md` naming app version 10 and worker version 9,
  its Layout bullet naming the overlay placement (`Now: toolkit-polish
  R27`); the scene-workers spec's `overlay` `bottom-start` stating its
  half-width cap;
  `docs/README.md` links this spec's folder and ADR 0034; `<D>/docs/`
  (the new fields, message, roles and `own-enabled`); the scene-workers
  spec's messages and Scene nodes (`item.enabled`, `selection-focus`,
  `overlay`, `label-for`, `area-caret`), and the desktop spec's Menus look
  (the check gutter). The glossary needs no change.

### Schemas: `<D>/protocol/`

- **Job:** the spec's App interface.
- **Interface:** `app.kdl` version 10, version 9's messages kept:

  | Change | Fields |
  | --- | --- |
  | `item` | gains `enabled` bool `default=#true` (the own setting), `selection-focus` bool, `overlay` enum `overlay` (`none` 0, `bottom-start` 1) |
  | `set-text` | gains `label-for` i32 (-1, or the control the text names) |
  | `menu-item` | gains `checkable` bool; `checked` now allowed in every menu |
  | `area-caret` 88 (worker) | `window`, `node`, `line`, `column`, `selected`, `lines` (u64; `line`, `column`, `lines` min 1) |

  `worker.kdl` version 9: `menu-item` gains `checkable` and `checked`.
- **Entry points:** as now: the generated `protocol/app.h` and
  `protocol/worker.h`.

### Scene rules: `<D>/scene/`

- **Job:** the rules the toolkit refuses with and the worker rejects with;
  the shared line rule.
- **Interface:** `rules.h`: a `label-for` names, at the commit, a node of
  the window that is not a `text`, or is -1; a control removed later leaves
  the label unlinked. Roles gain `menu-item-checkbox`. `menus.h`:
  `MenuItemSpec` gains `checkable`, and an item is checkable when either
  flag is set (a version 9 pop-up's checked item stays checkable);
  `CheckMenus` no longer refuses `checked`; `HasCheckGutter(items)`, true
  when any item is checkable, is the one statement of R48.
  `kept_messages.h`: `area-caret` the latest per node. `text_lines.h` (new,
  pure): the mandatory breaks of the spec's Line (a CR LF one break), the
  one rule `text_rope` and the worker's `text_layout` use. `text_rope.h`:
  `Lines()`, `LineOf(byte)`, `LineStart(line)` and `CodePoints(start,
  end)`, a CR LF counting one, each O(log n) from the node sums, reading
  only the bytes beside its cut points.
- **Entry points:** as now, and `text_lines.h`.

### Drawing and themes: `<D>/drawing/`, `<D>/themes/`

- **Job:** R11 to R14, R22, the spec's Theme roles.
- **Interface:** `solibre.kdl` gains token `ink-disabled` (`#8a93a3`
  light, `#6b7386` dark, set from QEMU in the spike) and the spec's role
  table; `roles.h` lists each new role, and `theme`'s required roles gain
  them.
- **Entry points:** as now.

### Display core: `<C>/core/`

- **Job:** the forward of check marks to the desktop (R46).
- **Interface:** `workers` and `display_model` carry `checkable` and
  `checked` between the worker's `menu` and the desktop's `focused-menu`;
  `app_sessions` speaks worker version 9.
- **Entry points:** as now.

### Scene worker core: `<W>/core/`

- **Job:** the worker side of R1 to R6, R8 to R12, R16 to R18, R21 to R24,
  R27, R44, R46 to R50.
- **Depends on:** as now, and `scene/text_lines`.
- **Interface:**
  - `scene_tree`: `Item` gains `enabled`, `selection_focus`, `overlay`;
    `TextProps` gains `label_for`. `OwnEnabled(const Node &)` (the item's
    and the kind's flags) and `IsEnabledIn(tree, id)` (own, and every node
    above); `LinkedControl(tree, text)`, the control a label names, if it
    is there; `LinkedLabels(tree, control)`, the texts naming it, in tree
    order: the labelled-by relation (R18), whose one statement is each
    text's `label-for`. The choice-press and divider tests use
    `IsEnabledIn`.
  - `frame`: `ResolvedNode::enabled` is enabled in the window, from the
    node's own setting and its parent's resolved value. A node's look is
    disabled when the innermost control it is or lies in is disabled, or it
    is a text that is disabled or names a disabled control; a disabled
    text's color falls back to `text.body.disabled`. `RadioStop` skips
    options disabled in the window. No ring for a focused node with
    `selection_focus` that shows an inner selection (a grid of at least one
    row and column); a grid's outline is `grid.selection` while it has
    focus, `grid.selection.inactive` otherwise.
  - `layout`: an `overlay` `bottom-start` child takes no room in its
    parent's flow, sizes to its content up to half its parent's box width
    (a stated part of `bottom-start`, Documents), sits with its bottom leading corner on its parent's, and is placed, so
    drawn and hit, after its siblings.
  - `interaction`: a press and release on a text whose linked control and
    itself are enabled acts on the control (Approach); a press inside an
    overlaid node reaches nothing beneath it (R27).
  - `area_caret` (new, pure): `CaretOf(rope, caret, anchor)` gives the
    line, column, selected length and line count by R44's units, from the
    rope's sums alone (Approach). `window_scene` sends `area-caret` at the frame's end for each
    area whose caret, anchor or text serial changed since it last sent.
  - `pop_up_menu`: the gutter when `HasCheckGutter`; a checkable item's
    button has role `menu-item-checkbox`, its state the item's `checked`.
  - `text_layout`: its break test is `scene/text_lines`'.
  - `window_scene`, `worker`, `app_role`: their own-enabled copies go to
    `IsEnabledIn`; menu items carry `checkable`.
- **Entry points:** as now: each header in `<W>/core/`.

### Toolkit: `<K>/`

- **Job:** every row of the spec's Toolkit API; R1 to R4, R6, R15 to R20,
  R21's property, R25 to R33, R42, R44 to R47.
- **Depends on:** as now (the rope's new sums come with `scene/text_rope`).
- **Interface, public:**
  - `widget.h`: `SetEnabled(bool)` (the own setting, `std::expected<void,
    Error>`), `IsEnabled()`, `IsEnabledInWindow()`. `Select<T>` keeps
    `SetEnabled(index, enabled)` and brings the base's in with `using`.
  - `label.h`: `SetFor(Widget &control)`, `std::expected<void, Error>`,
    `kOutOfRange` for a `Label`; `ClearFor()`.
  - `status_bar.h`: `StatusBarSize {kSmall, kLarge}`; `StatusBarStyle`
    (`Short()`, `FullWidth(StatusBarSize = kSmall)`, `IsFullWidth()`,
    `Size()`); `StatusBar(Application &, StatusBarStyle = Short())`;
    `Add`, `Insert`, `Remove` templates and `Clear()` as `Toolbar`'s, each
    template refusing a short bar first; `SetShown(bool)`, `IsShown()`;
    `SetText`, `SetEdgeLine`, `ShowMessage`, `ClearMessage`.
  - `text_area.h`: `TextAreaCaret {line, column, selected, lines}`
    (`std::size_t`); `Caret()`; `OnCaretChanged(handler(const
    TextAreaCaret &))`, called only when a report differs from the last.
  - `menu.h`: `MenuItem::SetChecked(bool)`, `IsChecked()`. `types.h`:
    `MenuItemInfo` gains `std::optional<bool> checked`, none for an item
    that isn't checkable (ADR 0023). `pop_up_menu.h`: `SetChecked` now
    makes the entry checkable.
- **Interface, inside:**
  - `core/node_state`: `Properties` gains `label_for`; `NodeState` gains
    `EnabledInWindow()` (its parent chain, as `InHiddenBox`), its linked
    labels in link order, and the link's upkeep on both ends: either end's
    destruction ends it (R19).
  - `core/edits`: `SetLabelFor`, `SetSelectionFocus`, `SetOverlay`.
  - `core/window_model`: writes the own setting into each message's
    `item.enabled` and its kind's `enabled`; sends `label-for` while both
    ends are in its window, else -1; gives a control with no custom label
    its linked labels' texts joined by a space (R18), and re-sends it when a
    linked label's text or the link changes.
  - `core/dispatch`, `core/widget_node`: `area-caret` to its text area.
  - `core/menu_model`, `core/pop_up_items`, `core/desktop_events`: each
    item's `checked`, none until first set; `checkable` on the wire.
  - `core/looks`: the two bar looks and their sizes (spec Status bar
    looks).
  - `api/`: `widget` (the setting; a `detail` label target, the input node
    a link names, set by `Switch` and `SearchField`); `label`;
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

- **Job:** R34 to R36, R43.
- **Interface:**
  - Files: `BuildStatusBar` makes a small full-width bar holding one
    growing centered `Label`, which takes the status text.
  - Spreadsheet: `Build` ends the column in a small full-width bar holding
    one `Label`; `ShowAddress` sets it with the toolbar's box.
  - Text Editor: `core/status_texts` (new, pure) words R36's first three
    texts. `view_menu` (new): `ViewMenu`, made in `RunTextEditor` before
    the controller, so the factory captures it and it outlives every
    document, owns the shown flag and the open documents. Its `AddMenu()`,
    called in `start` once `controller.Start()` returns, adds the `View`
    menu after `Edit` with its `Status Bar` item, and a pick sets each
    document's bar. `TextDocument` takes the `ViewMenu &`, joins it in its constructor and
    leaves in its destructor, builds R36's bar in `Fill` with the current
    flag, and follows `OnCaretChanged`.
- **Entry points:** as now; `view_menu.h` and `core/status_texts.h` for
  `<TE>`'s other files and tests.

### Demo: `<DM>/`

- **Job:** R37 to R40, R51.
- **Interface:** `pages/controls_page` (R37, R38), `pages/behavior_page`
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

- **App to worker:** `item.enabled` and the kind's `enabled` become
  `OwnEnabled`; `label-for` becomes `TextProps::label_for`, checked at the
  commit; `selection-focus` and `overlay` stay on the node's `Item`;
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
- **Text Editor's caret** (R36, R44): a key moves the caret → the frame
  ends → `area-caret` → `TextArea` → `OnCaretChanged` → the bar's labels.
- **Text Editor's View menu** (R43): `RunTextEditor` makes the `ViewMenu`,
  then the controller; `start` runs `controller.Start()` (File, Edit, the
  first document joining the `ViewMenu`), then `AddMenu()`. `Status Bar` picked → `ViewMenu` flips
  its flag and the mark → `SetShown` on every open document's bar.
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
controller, it outlives every document, which leaves it on destruction.

## Errors

- **Worker:** a broken `label-for` rule is a protocol error at the commit,
  as `focus-stop`'s is.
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
  the bar's hide and show rules for each style; `Caret()` before the first
  report; a key taker in a disabled container taking nothing.
- **Scene rules:** the rope's new sums and queries against a plain scan,
  after random edits, with breaks and CR LF pairs split across chunk joins,
  and under failing allocations.
- **`worker-core`:** `IsEnabledIn` and the resolved frame (R2 to R5, R10),
  the label's look and click for each kind of control (R16, R17),
  `LinkedLabels` (R18), R21 to R23 (R23 on a tree built with a zero-row
  grid), the overlay's layout and press, `area_caret`'s units (tabs, CR
  LF, a combining mark, a final break, an empty text) and its
  once-per-frame send, the gutter. The report reads the same bytes for the
  same caret moves, edits and Super+A in a 1 MiB and a 128 MiB text
  (text-editor R45).
- **`worker-render`:** reference cases for Q1's looks in both variants.
- **Demo:** `demo-render` for the changed pages.
- **Desktop:** `MenusOf` and `MenuView` with checked items.
- **Text Editor:** `status_texts`; `ViewMenu` with two documents.
- **Audit:** version 10 and 9 seeds and harness cases for each new or
  changed message; the smoke test (Q2).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Toolkit (`widget.h`, `node_state`, `window_model`), Schemas |
| R2 | Scene worker core (`scene_tree`, `frame`, `interaction`), Toolkit (`window`, `select`, `link`) |
| R3 | Scene worker core (`frame`, focus) |
| R4 | Toolkit (`node_state`), Scene worker core (`scene_tree`) |
| R5 | Scene worker core (`scene_tree`) |
| R6, R7 | Scene worker core (`frame`), Drawing and themes |
| R8, R9 | Toolkit (`api/` setters), Scene worker core (`frame`), Drawing and themes |
| R10 | Scene worker core (`frame`) |
| R11, R12, R13, R14 | Drawing and themes, Toolkit (`link`) |
| R15 | Toolkit (`label.h`, `node_state`) |
| R16 | Scene worker core (`frame`, `scene_tree`), Schemas, Scene rules |
| R17 | Scene worker core (`interaction`) |
| R18 | Toolkit (`window_model`), Scene worker core (`scene_tree` `LinkedLabels`), Scene rules (`label-for`) |
| R19, R20 | Toolkit (`node_state`, `window_model`) |
| R21, R22, R23, R24 | Scene worker core (`frame`), Toolkit (`grid`), Drawing and themes, Schemas |
| R25 | Toolkit (`stack_sidebar`) |
| R26, R28 to R33, R42, R45 | Toolkit (`status_bar.h`, `looks`) |
| R27 | Toolkit (`status_bar`), Scene worker core (`layout`, `interaction`), Schemas |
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
| R50 | Scene worker core (`pop_up_menu`), Scene rules (roles) |
| R51 | Demo (`run_demo`, `window_parts_page`) |
| Q1 | Testing (`worker-render`, `demo-render`) |
| Q2 | Smoke test |

## Boundary rules

Each is a `check-lines.sh` rule run by `gate.bash`, with a breach patch in
`scripts/breaches/` that it refuses, landing in the first batch before the
code it covers; the earlier rules stand, `node-kinds` among them.

- **One reader of a node's own setting** (`own-enabled`, new, ADR 0034): in
  `<W>/core/`, outside `scene_tree.cc`, no line reads a kind's `enabled`
  member through its props (`props`, `p`, `m`, `concrete` or a kind's
  name, then `.enabled` or `->enabled`), or the item's (`item.enabled` or
  `item->enabled`, alone or after `.` or `->`). Breaches: `frame.cc`'s
  `RadioStop` reading `props.enabled`, as it does today; `frame.cc`
  reading `node.item.enabled`. The first batch moves
  `EnabledOf` and `window_scene`'s own-enabled test into `scene_tree`.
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
