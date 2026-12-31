# Design: grid-editor-follow-ups

## Kind of software

[Libraries](libraries.md) for the toolkit, whose public API gains R24's
function and whose internals Parts B and C tidy. The display worker is an
OS component and Spreadsheet and the demo are desktop apps; each changes
only behind the boundaries it has today.

## Approach

**Parts B and C** move code without changing it: each helper takes the
lines it replaces, in their order. R1 keeps `linked_usable` a `bool`, with
no default: the one production caller already has a `bool`
(`HasUsableLinkedField()`), and every test call writes
`/*linked_usable=*/true`, which clang-tidy's argument-comment check keeps
true to the parameter's name. R6's rule lives in a private
`core/text_cut.{h,cc}`, so `GridEditor` and Spreadsheet's grid-loop test,
which builds `core/grid_editor.cc` without `api/`, reach it. R24's public
function is declared in a new public header, `<solibre/toolkit/text_cut.h>`,
and defined in `api/` as a one-line forward to it, as every other exported
function is defined in `api/`; `toolkit_allowed` stays as it is. The
public function is one exception to ADR 0035; see ADR 0045.

**Part A** is all in the display worker, which already holds everything
the grown box needs: the cell editor's text in the tree, the cell's kind in
the grid's cells, and the cell area. Each frame, `PlaceOfGrid` gives
`GridView::Shown` the open editor's cell and text, and `Shown` works out
the cell editor's place, measured over that text, and sets the selection
box to it, so the picture's outline goes around the grown editor (R18). The Resolver then places the field on that
box as today: its fill covers the cells and lines beneath (R17), its hit
box is the grown box (R20), and its own scrolling keeps the caret in view
within the grown width (R15). A right-aligned cell's fit rule (R19, R25) is
decided once, in `grid_view.cc`, for the cell texts and the editor alike,
and both draw an ended text through one function of `grid_picture.h`, so
they land on the same device pixel. No message changes (R21). See ADR 0045.

Alternatives turned down:

- **The toolkit sizing the cell editor** (a box override in a message): it
  needs a new message, against R21, and the toolkit has no text metrics.
- **A separate outline around the grown box** drawn by the Resolver: the
  grid's picture already draws one outline from `GridShown::selection`;
  giving it the grown box keeps one outline.
- **A two-value enum for R1:** the production caller would convert its
  `bool` to it, and the argument comment already names the value at each
  test call.
- **R24's function in `types.h`:** that header holds the toolkit's plain
  types; a function of its own reads better in its own header.

Spreadsheet's own cut copies (`core/edit_flow.cc`, `core/shown.cc`) stay:
its core names no toolkit header (Boundary rules), and R6 names only the
toolkit's and the demo's copies. The same rule bears on R8 (Spreadsheet,
below).

## Components

### Toolkit public API (`include/solibre/toolkit/`, `api/grid.cc`, `api/text_cut.cc`)

- **Job:** R24's cut function; `Grid::OpenEdit` cuts through the core's
  rule (R6).
- **Depends on:** toolkit core, as today.
- **Interface:** `text_cut.h` declares
  `SOLIBRE_TOOLKIT_EXPORT std::string_view CutAtCharacter(std::string_view
  text, std::size_t limit)`, the R24 rule, which `api/text_cut.cc` defines
  as a forward to the core's `CutAt`. `toolkit.h` includes it.
  `api/grid.cc` loses its `CutAt` copy and its constants.
- **Entry points:** `<solibre/toolkit/text_cut.h>`, `<solibre/toolkit/grid.h>`.

### Toolkit grid core (`core/`)

- **Job:** the grid's edits, and keeping its fields in step.
- **Depends on:** the scene rules and geometry, `protocol/app.h`, and the
  plain public headers, as today.
- **Interface:**
  - The private `core/text_cut.{h,cc}` holds `CutAt(text, limit)`, R24's
    rule and its continuation constants, the one copy R6 asks for.
  - **`GridEditor`:** `OpenEdit(cell, field, text, seen, bool
    linked_usable)` with no default (R1). `Key`, `Press`,
    `LinkedFieldPressed` and `EditKey` take no `room`; `EventsOfEnding` and
    the room guards go, and the header's comments lose the outbox limit
    (R3). The private `StartEdit(GridEffects &, bool in_linked_field)` makes
    a pending edit if there is none, marks it in the linked field when
    asked, emits `kStartEdit` with that flag and sets `start_serial_`; F2,
    a double press and `LinkedFieldPressed` call it. The private
    `DropPending(GridEffects &)` resets the pending edit, emits `kDropped`
    and sets `drop_serial_`; Escape and `Select` call it (R2). `Cut` and
    `PopCharacter` call the core's `CutAt`: dropping the last character is
    cutting at one byte less than the text's size (R6).
  - **`GridInput`:** `kNoLimit` goes (R3).
  - **`NodeState`:**
    - The private static `SetMirrored(NodeState *other, std::string_view
      text)` sets `other`'s text, if there is an `other`, and ignores a
      refusal; `OpenGridEdit` and `MirrorGridEdit` call it (R4).
    - `OwningGrid() const` is the grid that owns this field: the grid it is
      linked to, else its parent when that is a grid, else null.
      `UserEdited` calls it in place of its own lookup, and `OwnsField(f)`
      is `session_ != nullptr && f.OwningGrid() == this` (R5).
- **Entry points:** the private `core/` headers, which only the toolkit's
  `api/` and tests and Spreadsheet's grid-loop test include, as today.

### Display worker (`display-worker/core/`)

- **Job:** placing, sizing and drawing the cell editor, and drawing the
  pending and commit texts.
- **Depends on:** the scene rules and geometry, the protocol, as today.
- **Interface:**
  - **`grid_view.{h,cc}`:**
    - R9: `EditFieldPlace` becomes `CellEditorPlace`, and
      `GridView::EditFieldBox` becomes `CellEditorBox`.
    - `CellEditorPlace` gains `bool at_end`: the editor's text ends at the
      end text place (R19).
    - `Shown` takes the open cell editor's cell and text, when an edit is
      open in it, as an optional. `GridShown` gains the optional
      `cell_editor`, its `CellEditorPlace`, and `Shown` sets `selection`
      to that place's box, so `GridShown` stays everything the grid draws.
    - `CellEditorBox(cell, cells, text, measure, now)`, which `Shown`
      calls, gives the editor's box, scrolled, at R14's width. The limit edge is the nearer of the
      cell area's right edge and the last column's right edge, as
      scrolled. `shown` and `visible` are the grown box within the cell
      area (R16). `at_end` is the fit rule over the editor's text.
    - The fit rule lives once, in `grid_view.cc`: a cell is right-aligned
      when it holds a `kNumber` or `kEnd` cell, and a text fits it when its
      needed width, `measure` plus `kGridCellPadding` on each side, is at
      most the cell's width. `TextOf` sets `at_end` for a pending or commit
      text in a right-aligned cell when it fits (R25), where it is always
      false today; `CellEditorBox` sets `at_end` the same way.
  - **`grid_picture.{h,cc}`:** the new `EndTextX(const PixelRect &box,
    double text_width, double scale)` is where a text ends at a device
    box's end text place: the picture's `Text` at-end branch now, which
    calls it, and the cell editor (R19, R25).
  - **`window_scene.cc` `PlaceOfGrid`:** while the edit is open in the cell
    editor, it reads the editor's text from the tree, the same text the
    field lays out, and passes it and the cell to `Shown`; it copies the
    results and decides nothing (R14, R18).
  - **`frame.cc`:**
    - R7: the Resolver's `Hide(ResolvedNode &)` sets `hidden` and clears
      `visible` and `ring`, for `HideUnplacedCellEditors` and
      `PlaceCellEditor`'s closed editor. An open editor scrolled out of view
      still only clears `visible` and `ring`, and stays unhidden and
      focused, as now. `HasGrids()` replaces the guard in `KeepClippedGrid`
      and `ResolveGrid`.
    - `box_override_` and `clip_override_` become one
      `std::optional<CellEditorOverride>`: the box, the clip and an
      optional end box. `PlaceCellEditor` sets it once for the one field
      it resolves and resets it once after: the box is the grown box's
      `CellDeviceBox`, the clip stays the cell area, the field's
      `text_clip` is that box less its side paddings, and the end box is
      that device box when `at_end`.
    - `LayField` starts the text at `EndTextX(end box, own->width,
      scale_)` when the override has an end box, in place of the left
      padding. The
      caret, the selection and the press hits (`interaction.cc`, which
      reads `text_origin`) follow from that origin.
- **Entry points:** the worker's own `core/` headers, as today.

### Spreadsheet (`sheet_window.{h,cc}`, `core/edit_flow.h`, `core/sheet_session.h`)

- **Job:** R8. `SheetWindow`, `SheetSession`, `EditFlow` and `EditSink`
  carry where an edit is in place of `bool in_bar`. The core can't name
  the toolkit's `EditPlace` (Boundary rules), so, as R8 says, it is Spreadsheet's own `enum class EditIn : std::uint8_t
  {kCell, kFormulaBar}` in `core/edit_flow.h`, which `SheetWindow` maps to
  and from `EditPlace` in one function each way. `EditFlow::OnOpened` and
  `SheetSession::OnOpened` take no place.
  `edit_fixtures.h` and `test_sheet_session.cc` keep their logs.
- **Depends on:** public toolkit headers only in its views; standard
  headers and its own in its core.

### Demo grid edits (`org.solibre.demo/pages/grid_edits.cc`)

- **Job:** R6: `CutAtMost` and its constants go; a commit's text is
  `CutAtCharacter(text, 256)`.
- **Depends on:** public toolkit headers only.

### Tests and test support

- **Job:** R10 to R12, R22.
  - `CellEditorField()` in a new worker test header,
    `tests/display-worker/core/cell_editor_field.h`, which
    `test_cell_editor.cc` and `test_worker_render.cc` include, as the
    latter does `../core/placed.h`; padding as
    `scene::kGridCellPadding` there and in `test_grid.cc` (R10).
  - `KeyOn(node, keysym, text)` and `PressOnTheFirstCell(node, time)`, a
    count-1 press on A1, in `tests/api/harness.h`, replacing
    `test_grid.cc`'s `KeyOn` and `PressOn` and the demo's copies. The
    demo's `test_grid_edits.cc` loses the `jscpd:ignore` block around its
    copies, and its four "expect one set, else return" guards become
    `OnlySet()` (R11).
  - `test_grid.cc`'s long `InTurns` lambdas become named functions in its
    unnamed namespace (R12).
  - `tests/api/test_text_cut.cc`: R24's cases.

### Build and rules

- **Job:** `Makefile`'s `CXX_ALSO_spreadsheet-grid-loop` adds
  `core/text_cut.cc`. `check-lines.sh` is unchanged.

### Documents

- **Job:** R23 and R26.
  - ADR 0045, written with this design, and 0043's Status line; the
    builder adds 0045 to `docs/README.md`'s list.
  - The `Now: grid-editor-follow-ups R<n>` lines and change log rows that
    R23 lists, and one at each other spec place that says the editor has
    its cell's box, scrolls within its cell, or draws an edit, pending or
    commit text left-aligned in a right-aligned cell, found by searching
    `docs/specs/` for those phrases.
  - The toolkit's `Grid` reference (with `CutAtCharacter`), explanation
    and how-to; the display's `docs/reference.md`; Spreadsheet's
    `docs/explanation.md` and `docs/reference.md`.
  - The retaken `sheet window` references at scales 1 and 2 (R22).

## Boundary types

- **On the wire:** nothing new (R21).
- **In the worker:** the cell editor's text is the tree's `FieldProps`
  text; `measure` turns it into units, and `CellEditorBox` gives a
  `CellEditorPlace` in the grid's units. `PlaceCellEditor` turns that into
  device pixels through `CellDeviceBox`, as it does the cell today.
- **Spreadsheet:** the grid's `EditPlace` becomes `EditIn` in
  `SheetWindow`'s grid handlers, and back in `SheetWindow::OpenEdit`.

## Flows

- **An edit over a cell, each frame (R14 to R19):**
  1. `PlaceOfGrid` asks `Shown` for `GridShown`, with the open editor's
     cell and text; its cell texts follow R25's fit rule.
  2. With the edit open in the cell editor, `Shown` gets the grown box and
     `at_end` from `CellEditorBox`, and `selection` becomes that box.
  3. `ResolveGrid` paints the picture: cells, lines, headers, and the
     outline around the grown box.
  4. `PlaceCellEditor` resolves the field on the grown box, clipped to the
     cell area, its text started at the text place or ended by
     `EndTextX`, or `Hide`s it.
  5. The draw pass draws the field over the picture, then the outline in
     the overlay pass, as now.
- **Typing and deleting (R14, R15):** each edit changes the tree's text,
  so the next frame's width follows it. Past the limit edge, the field's
  own scroll keeps the caret in view within the grown box.
- **A number typed then committed (R25):** the pending `5`, the open edit,
  the commit text and the set cell each end at the end text place through
  `EndTextX` on the same cell device box.
- **Presses (R20):** hits are found in reverse tree order, so a press in
  the grown box hits the cell editor and places its caret; one outside it
  hits the grid, which commits and selects, as now.

## State and concurrency

No new state. The worker keeps no width: each frame works it out from the
tree, the cells and the scroll (R16). The Resolver's
`CellEditorOverride` lives only while `PlaceCellEditor` resolves the one
field. Threads are as
today.

## Errors

None new. Part B and C helpers keep the errors of the lines they replace;
`SetMirrored` ignores a refusal, as R8 of grid-cell-editor says.

## Dependencies

None new.

## Testing

- **Toolkit:** `test_grid_editor.cc`, `test_grid_input.cc` and the
  grid-loop test change only in their calls (R1, R3). `test_text_cut.cc`
  covers R24. The rest of Parts B and C pass on the existing tests (R13).
- **Worker:** `test_grid_view.cc` covers R14's widths, R16 and R25's
  `at_end` with a fixed-width `measure`, so each edge case is exact.
  `test_cell_editor.cc` resolves frames at scales 1 and 2 for R15, R17 to
  R20 and the R25 pixel match, comparing glyph origins between frames as
  grid-cell-editor's R6 test does.
- **Spreadsheet:** the retaken `sheet window` references, checked by eye
  (R22).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Toolkit grid core, Tests and test support |
| R2 | Toolkit grid core |
| R3 | Toolkit grid core, Tests and test support |
| R4 | Toolkit grid core |
| R5 | Toolkit grid core |
| R6 | Toolkit public API, Toolkit grid core, Demo grid edits, Build and rules |
| R7 | Display worker |
| R8 | Spreadsheet |
| R9 | Display worker |
| R10 | Tests and test support |
| R11 | Tests and test support |
| R12 | Tests and test support |
| R13 | Every component of Parts B and C |
| R14 | Display worker |
| R15 | Display worker |
| R16 | Display worker |
| R17 | Display worker |
| R18 | Display worker |
| R19 | Display worker |
| R20 | Display worker |
| R21 | Display worker |
| R22 | Tests and test support, Documents |
| R23 | Documents |
| R24 | Toolkit public API, Toolkit grid core, Tests and test support, Documents |
| R25 | Display worker |
| R26 | Documents |

## Boundary rules

- **`check-lines.sh` enforces these,** with the Makefile's per-kind include
  paths, as today:
  - The toolkit's `core/` includes only the scene, `protocol/app.h`, the
    public headers `error`, `modifiers`, `stock_icon` and `types`, and
    `<solibre/memory/memory.h>` (`toolkit_allowed`). Unchanged.
  - Spreadsheet's core includes only standard headers, its own and the
    memory library's (`spreadsheet_allowed`), and its kind names no
    toolkit source (`cross_tests`). Unchanged.
  - The worker's core names no toolkit path. Unchanged.
  - Spreadsheet's views and the demo include only `<solibre/toolkit/...>`
    public headers, never the toolkit's `api/` or `core/`.
- **Breaches today:** Spreadsheet's `tests/grid-loop/test_grid_loop.cc`
  includes `core/grid_editor.h` and the scene's grid headers, as
  grid-cell-editor's design says. It stays; its build now also names
  `core/text_cut.cc`.
- Outside each component, code and the component's tests use only its
  entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | `frame.cc`, `grid_view.cc` | The override's clip stays the cell area and the field's `text_clip` is the grown box less its paddings, as built; the grown width rounds up to a whole device pixel | Fix round 1: spec-reviewer 3, bug-reviewer 1 |
