# Design: grid-cell-editor

## Kind of software

[Libraries](libraries.md) for the toolkit's public `Grid`, the part whose
API changes. The display worker is an OS component and Spreadsheet and the
demo are desktop apps, but both change only behind the boundaries they
already have.

## Approach

`Grid` makes a `TextField`, its cell editor, in its constructor and joins it
under its own node with `detail::Parts::Join`, as `SearchField` joins its
field. In the scene tree the cell editor is then the `grid` node's one
child. It goes into and out of the window with the grid's subtree (R1), is
resolved and drawn after the grid, and is hit before it, since hits are
found in reverse tree order. The worker knows it as the grid's field child
from the first frame, so it is hidden whenever no edit is open over the
cell (R3), not only after the first `open-edit`. A new toolkit look,
`CellEditorLook`, gives it the cell's look (R5). The worker places it on
the cell's box, rounded to device pixels exactly as the grid's picture
rounds that box, so its text lands where the grid draws the cell's text
(R6). Now: grid-editor-follow-ups R14: the box grows right to its text's
width, up to the limit edge, and `EditFieldBox` is `CellEditorBox`. The grid's selection outline moves to the worker's overlay pass, so
it is drawn over the cell editor (R7). The toolkit's grid core keeps the
edit's fields in step after each user edit of either (R8, R9). See
ADR 0043.

Alternatives, each turned down in ADR 0043: the app still supplies the
field; a sibling the toolkit inserts; `Grid` as a box holding a grid node
and the field; one field editor per window. Also turned down:

- **Insetting the cell editor by the outline's 2 units** instead of
  drawing the outline over it: it keeps the draw order, but R5 gives the
  editor the cell's box. Its centering would also hold only while
  `font.body`'s line fits in 20 units, where Inter at 16 has 19.4.
- **Mirroring through a new `Grid` handler:** turned down by Q2.

The worker now takes a `grid` node's one `field` child, which no tree
could hold before. No message changes (R17), so the `app` interface stays
at version 12: a widened tree rule with no message change keeps the
version (spec, Interfaces).

## Components

### Scene rules and geometry (`src/services/org.solibre.display/scene/`)

- **Job:** the tree rules and grid geometry that the toolkit and the
  worker share.
- **Depends on:** nothing new.
- **Interface:**
  - `CheckChild` allows a `field` child under a `grid` parent that holds no
    child yet. Any other child under a grid breaks
    `Rule::kParentHoldsNothing`, as it does now. Its description becomes
    "parent is a text, field, surface or region, or a grid that holds its
    field", so the toolkit's `Error` gains no value.
  - `kGridCellPadding` (4) moves here from the worker's `grid_view.h` into
    `grid_geometry.h`, beside `kGridRowHeight`.
  - `GridField` becomes `{kCellEditor, kLinkedField}` (R16).
- **Entry points:** `scene/rules.h`, `scene/grid_geometry.h`,
  `scene/grid_keys.h`, as today.

### Toolkit public API (`include/solibre/toolkit/grid.h`, `api/grid.cc`)

- **Job:** `Grid` as the spec's Interfaces give it. It owns the cell
  editor and gives no access to it.
- **Depends on:** toolkit core, `api/parts.h`, `TextField`.
- **Interface:** `EditPlace`, `SetLinkedField`, `OpenEdit(row, column,
  place, text)`, and `OnStartEdit` and `OnOpened` with an `EditPlace`.
  - The new private member `std::unique_ptr<TextField> cell_editor_` is
    declared after `handlers_`.
  - The constructor styles the cell editor with `CellEditorLook`, turns off
    its undo (R4) and its first focus, and joins it.
  - `~Grid` calls `LeaveParent()` first, as `SearchField` does, so the
    window removes the grid's whole subtree in one change before the cell
    editor is freed.
  - `OpenEdit` maps `EditPlace` to `GridField` and gives the errors of R2.
    `kGridMessages` grows by one, for the other field's `set-field` (R8).
- **Entry points:** `<solibre/toolkit/grid.h>`.

### Toolkit grid core (`src/libraries/org.solibre.toolkit/core/`)

- **Job:** the grid's edits, its fields and keeping them in step.
- **Depends on:** the scene rules and geometry, and `protocol/app.h`.
- **Interface:**
  - **`NodeState`:**
    - `OpenGridEdit(Cell, EditPlace, text)` replaces the form that takes a
      `NodeState &`. After setting the text of the field the edit opened
      in, it sets the other field to that text, unless the other can't
      hold it (R8).
    - `CellEditor()` is the grid's field child, or null.
    - `SetLinkedField` and `LinkedField()` replace `SetBar` and `Bar()`;
      `linked_` and `linked_of_` replace `bar_` and `bar_of_`.
    - `OwnsField(field)` is true for the linked field or the grid's own
      child.
    - `FocusOfGrid(kCellEditor)` is the cell editor's state.
    - The new `MirrorGridEdit(const NodeState &field)` runs when the user
      has edited `field`, a grid's cell editor or linked field. While an
      edit is open, it sets the grid's other field to `field`'s text with
      `Edit`, which runs no `OnEdited` handler (R9). A text the other
      field's rules refuse leaves it as it was (R8).
    - The new `UserEdited()` is the one entry for a user edit of a field's
      text, and keeps R9's order in one place. It returns at once for a
      move of the caret alone, as `FollowModel()` tells today. Otherwise
      it runs the app's handler, if the field has one, and applies its
      amendment. It then finds the field again by its id, never keeping
      itself across the handler. Its caller gives it the way to do so, a
      `NodeFinder` that looks the id up in the window map (`FieldTexts` for a
      worker's edit, `Dispatch` for the toolkit's own text input), since a node
      holds no registry of windows and the handler may destroy its window. It
      then calls the owning grid's
      `MirrorGridEdit`. The owning grid is the one in its `linked_of_` or
      its grid parent. The mirror runs whether or not the field has a
      handler (`Events()` may be null), and whatever the handler returned.
  - **`FieldTexts::Follow`** and **`NodeState::TypeIntoOpenField`** each
    call `UserEdited()` in place of their own handler call, so the
    generic field code knows nothing of grids. `TypeIntoOpenField` now
    applies the handler's amendment too.
  - **`GridSession`** drops `EditField`/`SetEditField`: the grid's child is
    the cell editor, found through the node.
  - **R16's renames:** `GridFocus` becomes `{kNone, kGrid, kCellEditor,
    kLinkedField}`, `GridEditor::BarPressed` becomes `LinkedFieldPressed`,
    `GridInput::BarPress` becomes `LinkedFieldPress`, and each `in_bar`
    becomes `in_linked_field`.
  - **`CellEditorLook()`** in `looks.cc`:
    - role `text-field`, no label;
    - no size of its own;
    - fill `grid.fill`;
    - border width 0, no radius, `item.focus_ring` off;
    - padding 0 above and below, `kGridCellPadding` at each side;
    - font `font.body`, color `text.body` (R5).
- **Entry points:** the toolkit's private `core/` headers, which only the
  toolkit's `api/` and its tests include, as today.

### App interface (`protocol/app.kdl`)

- **Job:** R16's renames: `set-grid`'s `bar` becomes `linked-field`, and
  `grid-draw-pending`'s `in-bar` becomes `in-linked-field`. Every type,
  bound, place and id is kept (R17).
- **Interface:** the comments of `set-grid`, `open-edit` and
  `grid-pointer` say that `open-edit`'s `field` is the grid's linked field
  or its cell editor, the grid's one child.
- **Entry points:** the generated `protocol/app.h`, built from it and
  never committed.

### Display worker (`display-worker/core/`)

- **Job:** placing and drawing the cell editor and the outline.
- **Depends on:** the scene rules and geometry, the protocol.
- **Interface:**
  - **`WindowScene`:**
    - `GridState::edit_field` goes. `PlaceOfGrid` sets
      `GridPlace::cell_editor` to the grid's field child from the tree.
    - `ApplyGridCall(kOpen)` opens in the linked field or the cell editor
      by which one `open-edit`'s `field` names, and ignores a field that is
      neither.
    - `LinkedFieldOf` replaces `BarOf`.
  - **`frame.cc`:**
    - `PlaceCellEditor` replaces `PlaceEditField`. It hides the cell
      editor whenever `place.open` isn't `kCellEditor`.
    - Its box override is `CellDeviceBox` of the cell divided by the scale.
      `CellDeviceBox` is a new function in `grid_picture.h`, the rounding
      `Painter::Device` does now, which then calls it. With that box,
      `LayField`'s `Centred` gives the text origin the grid's `Text` does:
      the box's x plus 4 units, and its y plus half of what the box's
      height leaves after the text's (R6). `LayField` itself is unchanged.
    - The grid's outline is `grid.selection` while the window's focused
      control is the grid or its cell editor, and the window is active.
      Otherwise it is `grid.selection.inactive` (R7).
  - **`grid_picture.cc`:** the `Painter` gives the outline's four strips
    as their own parts, kept on the `ResolvedNode` beside `grid_parts`.
  - **`scene_draw.cc`:** `DrawOverlays` draws those strips before the
    grid's scroll bars, so the outline is over the cell editor and under
    the bars and rings.
  - **R16's renames:** `GridInput::Kind::kLinkedFieldPress`,
    `ResolvedNode::grid_linked`, and the `in_linked_field` and
    `linked_field` members.
- **Entry points:** the worker's own `core/` headers, as today.

### Spreadsheet (`sheet_window.{h,cc}`)

- **Job:** R10.
  - `Build` adds no edit field and calls `SetLinkedField(*bar_)`.
  - `WatchGrid` takes `EditPlace`.
  - `edit_`, `Mirror`, `Follow`, both `OnEdited` handlers, and the
    `opened_` and `pending_` state that only they used, go.
  - Each `OpenEdit` passes `EditPlace`.
- **Depends on:** public toolkit headers only, except the grid-loop test
  named under Breaches today.

### Demo grid edits (`org.solibre.demo/pages/grid_edits.{h,cc}`)

- **Job:** R12.
  - `WatchGridEdits(Grid &, cells)` sets the grid's `OnStartEdit`,
    `OnPending`, `OnCommit` and `OnClear` handlers; `CommittedText` joins the
    cell's shown text and a commit's text when it has `after_input`.
  - The handlers live as long as the page's grid, holding a shared
    `DemoGridCells`: each cell's shown text, cut at 256 bytes on a
    character boundary, with `after_input` joined.
  - A commit tries `SetCell(..., kNumber)` and falls back to `kStart` on
    `kTextInvalid`, so the demo has no Number parser of its own.
  - `AddGrid` in `collections_page.cc` seeds the cells and calls it.
- **Depends on:** public toolkit headers only.

### Documents

- **Job:** R11, R14, R15 and R18. Changes:
  - the earlier specs' `Now:` lines and change log rows (R14);
  - the two earlier Tree rules places, spreadsheet's (Scene nodes, "a
    `grid`'s parent rules are a `field`'s") and toolkit-demo's `Now:
    spreadsheet R13 (Tree rules)` line, each gaining a
    `Now: grid-cell-editor R1 (Tree rules)` line and a change log row: a
    `grid` may hold one `field` child, its cell editor, and any other
    child still breaks the rule (R1);
  - the toolkit's `Grid` reference, explanation and how-to;
  - the display's `docs/reference.md`, which gains the grid's one child;
  - Spreadsheet's `docs/explanation.md` and `docs/reference.md`;
  - ADR 0043, which amends ADR 0016, and 0016's Status line, now
    "amended by 0038, 0040 and 0043";
  - the retaken `sheet window` reference and the new `grid edit` case.

## Boundary types

- **`EditPlace`** (public) becomes `GridField` in `Grid::OpenEdit`. A
  `GridEvent`'s `in_linked_field` becomes an `EditPlace` in the handler
  calls in `widget_node.cc`.
- **On the wire:** `open-edit` carries the cell editor's or the linked
  field's node id, as today.
- **In the worker:** that id becomes `GridField` in
  `WindowScene::ApplyGridCall`.
- **In the cell editor's look:** `kGridCellPadding` is units, as a
  padding number.

## Flows

- **Opening over a cell (R2, R3, R8):**
  1. The app calls `OpenEdit(r, c, kCell, text)`.
  2. `NodeState::OpenGridEdit` passes it to `GridEditor::OpenEdit`, which
     gives the field: the linked field after a press there during a pending
     edit, else the cell editor.
  3. It queues `open-edit` with that field's id, sets that field to the
     text, then sets the other field to it.
  4. The worker's `ApplyGridCall` opens in the field the id names.
  5. `PlaceCellEditor` puts the cell editor on the cell, or hides it.
- **Typing in either field (R8, R9):**
  1. A worker edit reaches `FieldTexts::Follow`, or the toolkit's own text
     input reaches `TypeIntoOpenField`. Both call the field's
     `UserEdited()`.
  2. The app's `OnEdited` handler runs, for the linked field only, and its
     amendment applies.
  3. `MirrorGridEdit` sets the other field. All of this happens before the
     next message is read.
- **Commit, cancel and moves (R3):** unchanged. They read the open field's
  text through `NodeState::OpenField`, which is now the cell editor or the
  linked field.
- **Drawing (R5 to R7):**
  1. The grid's picture is drawn.
  2. The cell editor is drawn on its snapped box, clipped to the cell area;
     its text and selection are clipped also to that box less its side
     paddings (R5).
  3. The overlay pass draws the outline, then the scroll bars, then the
     rings.
- **Leaving (R1):** the grid's destructor or `Release` takes its subtree
  out of the window, the cell editor with it. `linked_of_` is cleared as
  `bar_of_` is today.
- **The demo (R12):** an `OnStartEdit` with `kCell` opens with the cell's
  shown text. An `OnPending` with no edit open opens with `""`, which
  holds the pending text. `OnCommit` sets the cell, and `OnClear` clears
  it.

## State and concurrency

- **`Grid`** owns its cell editor's `TextField` and, through it, its
  `NodeState`. The window's model holds that state by pointer while the
  grid is in the window, as it does every node's.
- **The app** owns the linked field. The grid holds it by pointer, cleared
  when either is destroyed, as today.
- **The worker** keeps no cell editor id of its own: it reads the grid's
  child from the tree each frame.
- **Threads:** the toolkit and its handlers run on the app's one thread.
  `MirrorGridEdit` runs inside the call that took the edit, so no key can
  come between an edit and its mirror.

## Errors

- **`OpenEdit` and `SetLinkedField`:** `kOutOfRange` as R2 says, and
  nothing changes.
- **A mirror the other field refuses** (its max length, or the window's
  text limit) leaves that field as it was. It is not reported (R8).
- **The cell editor's join** in the constructor can't fail, since both
  nodes are free and the rule allows it. It is `[[maybe_unused]]`, as in
  `SearchField`.
- **Joining a grid** now counts one more node and one more level. Near the
  window's limits, a grid that fitted before gives `kTooManyNodes` or
  `kTooDeep` from `Add`, with the window unchanged.
- **The worker:** a tree with a second child, or a non-field child, under
  a grid is refused with `kParentHoldsNothing`, as other rule breaks are.

## Dependencies

None new.

## Testing

- **Toolkit:** the fake-worker tests in `tests/api/test_grid.cc` cover
  R1 to R4, R8, R9 and R16. They also cover the new rule, through
  `NodeState`'s placement tests. The `grid edit` reference case is
  R13's.
- **Worker:**
  - **R6:** a native test resolves and draws one frame with the pending
    text and the next with the edit open, at scales 1 and 2. It checks
    that the cell text's glyph origins in the first equal the cell
    editor's in the second.
  - **R7:** a native test checks the outline's color, and that its strips
    come after the cell editor's fill in the draw list.
- **Codec:** the round-trip and seed checks pin R17.
- **Spreadsheet:** its window tests and the `sheet window` reference pin
  R10 and R11. `tests/grid-loop/test_grid_loop.cc` changes only in names
  (R16, R17).
- **Demo:** `tests/render/test_grid_edits.cc`, against the toolkit's fake
  worker, pins R12.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Toolkit public API, Toolkit grid core, Scene rules and geometry, Documents |
| R2 | Toolkit public API, Toolkit grid core |
| R3 | Toolkit grid core, Display worker |
| R4 | Toolkit public API |
| R5 | Toolkit grid core (`CellEditorLook`), Display worker |
| R6 | Display worker, Scene rules and geometry |
| R7 | Display worker |
| R8 | Toolkit grid core |
| R9 | Toolkit grid core |
| R10 | Spreadsheet |
| R11 | Spreadsheet, Documents |
| R12 | Demo grid edits |
| R13 | Toolkit public API, Display worker, Demo grid edits |
| R14 | Documents |
| R15 | Documents |
| R16 | Toolkit public API, Toolkit grid core, App interface, Display worker, Scene rules and geometry |
| R17 | App interface |
| R18 | Documents |

## Boundary rules

- **CMake target links enforce these,** per the C++ guide's
  `tools.md`.
  - The toolkit never includes the display worker's headers. It shares
    only the display's `scene/` and generated `protocol/` headers, which is
    why `kGridCellPadding` moves to `scene/grid_geometry.h`.
  - Spreadsheet and the demo include only `<solibre/toolkit/...>` public
    headers, never the toolkit's `api/` or `core/`.
- **No caller can reach the cell editor:** C++ access control enforces
  it. `cell_editor_` is a private member of `Grid`, and no public toolkit
  call returns it or a `Widget *` to it.
- **Breaches today:**
  - Spreadsheet creates and places the grid's edit field in its own
    layout. R10 removes it.
  - Spreadsheet's `tests/grid-loop/test_grid_loop.cc` includes the
    toolkit's internal `core/grid_editor.h` and the display's
    `scene/grid_geometry.h` and `scene/grid_keys.h`, and uses
    `display::GridField`. It stays: it runs the toolkit's `GridEditor`
    against Spreadsheet's `SheetSession`, which no public header exposes.
    R16's rename changes only its names (`kEditField` to `kCellEditor`,
    `kBar` to `kLinkedField`, `in_bar` to `in_linked_field`).
- Outside each component, code and the component's tests use only its
  entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-30 | Display worker | Drawing step 2: the cell editor's text and selection are clipped to its box less its side paddings | `DrawText` clipped a field's glyphs to its whole box, so scrolled text showed in the paddings, against R5 |
| 2026-12-30 | Toolkit grid core | `UserEdited` takes a `NodeFinder` from its caller, which finds the node again by id after the handler | `NodeState` has no way to find a window by id, and the handler may destroy the window; `FieldTexts` and `Dispatch` already hold the window map |
| 2026-12-30 | Toolkit grid core | `OpenGridEdit` takes the public `EditPlace`, not `GridField` | The toolkit's layer rule forbids `api/` including `scene/`, so `Grid::OpenEdit` can't name `GridField`; the core maps the place itself |
| 2026-12-30 | Demo | `WatchGridEdits` sets no `OnCancel` handler (R12 names none); the test is `tests/render/test_grid_edits.cc`; the after-input rule is the free function `CommittedText`, tested on its own | The demo opens every edit as it starts, so no commit reaches it before the edit opens and only a direct call proves the rule |
