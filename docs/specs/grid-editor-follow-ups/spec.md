# Spec: grid-editor-follow-ups

## Summary

Three follow-ups to grid-cell-editor (ADR 0043). Part A, the only one a user
sees: while an edit is open over a cell, the grid's cell editor widens past
its cell as its text needs room, covering the cells beside it, as other
spreadsheets do, in place of scrolling the text inside the cell's width.
Part B: eleven cleanups deferred from grid-cell-editor's review. Part C:
`GridEditor::OpenEdit` loses its silent `linked_usable = true` default, so
no future caller can bring back the edit-in-no-field bug. Parts B and C
change no behavior. Every app with a `Grid` gets Part A: Spreadsheet and the
toolkit demo's Collections grid.

## Scope

**In scope:**

- The toolkit's `Grid` internals, the display worker's placing and drawing
  of the cell editor, Spreadsheet's edit flow, the demo's grid page, and
  their tests (R1 to R13), and the toolkit's public cut function (R24).
- The cell editor's growth and its look (R14 to R21), its tests, its
  reference images, the specs and docs that describe its box (R22, R23),
  and a decision record amending ADR 0043 (R26).

**Out of scope:**

- Growing the cell editor downward by wrapping its text onto more lines
  (Excel's behavior past its limit).
- Committed text overflowing into empty neighbor cells: cells still clip
  their text at their edge (spreadsheet R14).
- The pending and commit texts' drawing, apart from their alignment in a
  right-aligned cell (R25): they still clip at the cell's edge, and
  nothing grows before an edit opens or after it commits.
- The worker's `KeepClippedGrid` running the full layout for a grid
  scrolled wholly out of view, until a window may hold more than one grid.
- The two failures already on master: the audit's text area speed check
  and the stale fuzz corpus.

## Definitions

- **Cell editor, linked field, `EditPlace`:** see the glossary and
  grid-cell-editor's spec. "Formula bar" appears only inside Spreadsheet.
- **Text place:** as grid-cell-editor Definitions: `kGridCellPadding`,
  4 units, in from the cell's left edge, centered on the row's height.
- **End text place:** `kGridCellPadding` in from the cell's right edge,
  centered on the row's height, where the grid ends a `kEnd` or `kNumber`
  cell's text (`grid_picture.cc`).
- **Right-aligned cell:** a `kEnd` or `kNumber` cell.
- **Needed width:** a drawn text's width in `font.body`, plus
  `kGridCellPadding` on each side. The cell editor's is its whole text's.
- **Limit edge:** the x the cell editor never grows past: the right edge
  of the grid's visible cell area, which ends where its vertical scroll bar
  starts, or the last column's right edge if that is nearer.
- **No behavior change:** for every app, the toolkit's public API, the app
  interface's messages and version, every frame the worker draws, and the
  committed fuzz seed corpora are byte-for-byte as before the change. Every
  existing test passes unchanged, except a test that is itself the subject
  of the requirement, which changes only as that requirement says. A test
  is added only where a helper gains logic of its own.

## Requirements

### Part C: no default for linked_usable

- **R1:** `GridEditor::OpenEdit` has no default for whether the linked
  field is usable: a call that leaves it out doesn't compile. Every caller
  says it, `NodeState::OpenGridEdit` from `HasUsableLinkedField()` as now,
  and the tests in `tests/core/test_grid_editor.cc`, `test_grid_input.cc`
  and Spreadsheet's `test_grid_loop.cc` explicitly or through one test
  helper. The parameter may be a bool or a two-value enum (design's
  choice). No behavior change.

### Part B: cleanups, no behavior change

Each of R2 to R13 is a No behavior change, except that R6 adds R24's
public function to the toolkit's API.

- **R2:** (brief B4) `core/grid_editor.cc` starts a pending edit through
  one `StartEdit` helper and drops one through one `DropPending` helper;
  neither sequence (reset, emit, serial) is written out elsewhere.
- **R3:** (brief B5) `GridEditor` takes no `room` parameter:
  `room`, `EventsOfEnding`, the `room >= 1` guards and `grid_editor.h`'s
  outbox-limit text go, and `core/grid_input.cc` passes no `kNoLimit`.
- **R4:** (brief B2) `NodeState::OpenGridEdit` and `MirrorGridEdit` set the
  other field through one `SetMirrored` helper, which ignores a refusal
  (grid-cell-editor R8). Neither writes the set-and-ignore itself.
- **R5:** (brief B3) Which grid owns a field is worked out in one place,
  used by `NodeState::UserEdited` and `OwnsField`. `UserEdited` keeps
  recording the edit and running the app's handler and its amendment,
  with finding the grid split off.
- **R6:** (brief B1) The cut-at-a-character-boundary rule lives once in the
  toolkit core, called from `Grid::OpenEdit` and `GridEditor`; `api/grid.cc`
  and `core/grid_editor.cc` hold no copy of it or its continuation
  constants. That one copy is R24's public function. The demo's
  `CutAtMost` and its continuation constants go: the demo calls R24's
  function, still cutting a commit's text at 256 bytes on a character
  boundary (grid-cell-editor R12).
- **R24:** The toolkit's public API gains one function that returns the
  longest start of a text that is at most a given number of bytes and ends
  on a UTF-8 character boundary: the whole text when it is no longer, and
  an empty one for a limit of 0. It validates nothing: from the limit it
  backs up only over continuation bytes (`10xxxxxx`), stopping at the
  first other byte or at the text's start, as the three copies R6 replaces
  do. Its name and header are the design's. It is documented in the
  toolkit's reference, and a native test covers a text under, at and over
  the limit, a cut that would split a 2-, 3- and 4-byte character, and
  malformed input: a run of continuation bytes at the cut, and a stray
  lead byte just before it. This is an addition under ADR 0016; nothing else
  in the public API changes.
- **R7:** (brief B6) In `display-worker/core/frame.cc`, one `Hide` helper
  hides a cell editor wherever `HideUnplacedCellEditors` and
  `PlaceCellEditor` do it today, and one `HasGrids` check replaces the
  guard in `KeepClippedGrid` and `ResolveGrid`.
- **R8:** (brief B7) Spreadsheet passes where an edit is through
  `SheetWindow`, `SheetSession` and `EditFlow` in place of a bool `in_bar`:
  its core uses its own two-value type, since the core may not name
  toolkit types, and `SheetWindow` maps it to and from the grid's
  `EditPlace`. Its `OnOpened` handler has no unused parameter. Its names and
  comments may still say formula bar.
- **R9:** (brief B10) No display worker identifier says `EditField`:
  `EditFieldBox`, `EditFieldPlace` and the like are named for the cell
  editor, such as `CellEditorBox` and `CellEditorPlace`.

### Part B: test cleanups

- **R10:** (brief B8) The worker tests `test_cell_editor.cc` and
  `test_worker_render.cc` build the cell editor's field from one shared
  `CellEditorField()` fixture, and every test that pads by the cell
  padding, `test_grid.cc` included, uses `scene::kGridCellPadding`, never
  a literal `4` or `"4"`.
- **R11:** (brief B9) `KeyOn` and the grid press live once, in the
  toolkit's shared test support (such as `tests/api/harness.h`), used by
  `test_grid.cc` and the demo's `test_grid_edits.cc`. The `jscpd:ignore`
  block that hid the demo's copy goes, and the duplication check passes
  without it. The demo test's "expect one set, else return" guard is one
  `OnlySet()` helper.
- **R12:** (brief B11) `TestAGridIsRefusedWithTooManyNodesWhenItsCellEditorHasNoRoom`
  fills the window through a named helper in `test_grid.cc`'s unnamed
  namespace, not a lambda, as do the other `InTurns` lambdas of over 5
  lines near it unless the harness needs their capture.
- **R13:** After Parts B and C, the gate passes with no reference image,
  boxes file or seed corpus rewritten.

### Part A: the cell editor grows past its cell

- **R14:** While an edit is open in the cell editor, its width is
  max(the cell's width, min(the needed width, the limit edge less the
  cell's left edge)): never less than the cell's width, which wins where
  the limit edge lies left of the cell's right edge, as for a cell partly
  under the vertical scroll bar; there what passes the limit edge is
  clipped as R16 says. It grows to the right
  from the cell's left edge, whatever the cell's kind, and to the text's
  width, never in steps of whole columns, as Qt's `QExpandingLineEdit`
  does (source: research/cell-editor-growth.md). Its height is the row's
  height. Its width follows the text as it changes: typing widens it,
  deleting narrows it back, down to the cell's width. The needed width is
  rounded up to a whole device pixel at the window's scale before the
  rule applies, so the device box, rounded to the nearest pixel, is never
  narrower than the text it holds (R19's pixel match).
  Acceptance: in a 100-unit column, `hi` leaves the editor 100 units wide;
  text needing 150 units makes it 150 units wide while the limit edge is
  at least 150 units right of the cell's left edge.
- **R15:** Once the needed width passes the limit edge, the editor is as
  wide as R14 gives, and its text scrolls inside it to keep
  the caret in view, between 4 units in from each of its side edges, as
  grid-cell-editor R5 says of the cell. It never wraps or grows down.
- **R16:** The growth is reckoned against where the cell is in each frame:
  when the grid scrolls with an edit open, the editor moves with its cell,
  its width changing only as the limit edge allows, and it is clipped to
  the cell area and hidden when wholly clipped, as grid-cell-editor R3
  says.
- **R17:** The grown part covers the cells it lies over with `grid.fill`:
  no neighbor cell's text and no grid line shows inside the editor's box.
- **R18:** The selected cell outline goes around the whole grown editor,
  in `grid.selection` or `grid.selection.inactive` as grid-cell-editor R7
  says, and is drawn wholly visible, the editor's fill covering none of it.
  Neighbor cells outside the editor's box draw as they do now.
- **R19:** Where the editor's text, caret and selection lie:
  - in a `kStart` cell, and in any cell whose needed width is past the
    cell's width, they start at the cell's text place, also where the
    editor can't grow, as in the last column (R15 then scrolls the text);
  - in a right-aligned cell while the needed width is at most the cell's
    width, the text ends at the end text place, as the grid draws that
    cell's text (the fit rule).

  So a right-aligned cell's text moves from the end text place to the text
  place at the keystroke that first makes the needed width pass the cell's
  width, and back at the one that brings it within, as LibreOffice Calc
  does for a number with default alignment (source:
  research/cell-editor-growth.md). This replaces grid-cell-editor R5's
  "a `kNumber` or `kEnd` cell's edit is left-aligned". The editor draws its
  text at the same device pixel, across and down, as the grid draws the
  same text in that cell with that alignment (left-aligned at the text
  place, or ended at the end text place), at scales 1 and 2:
  grid-cell-editor R6's match, extended to right-aligned cells and to a
  grown editor.
- **R20:** Nothing else about an edit changes: its keys, commit, cancel and
  moves; the 1,024-byte limit; keeping the edit's fields in step; and the
  cell editor hidden while the edit is in the linked field, where nothing
  grows. A press inside the editor's box, its grown part included, is a
  press on the cell editor and places the caret; a press on a cell
  outside the box commits and selects it, as spreadsheet R20 says.
- **R21:** The app interface stays at version 12, with no message added or
  changed: the worker places and sizes the grown editor from what it has.
  If the design finds a message must change, that is an open question.
- **R25:** In a right-aligned cell, the worker draws a pending text and a
  commit text by R19's fit rule, as it now draws them at the text place in
  every cell: each ends at the end text place while its needed width is at
  most the cell's width, and otherwise starts at the text place, clipped at
  the cell's edge as now. The needed width here is that of the text the
  worker draws in the cell. A `kStart` cell draws them as now, and so does
  an empty cell, so a number typed on an empty cell still moves to the end
  text place when the app sets it. So a number's
  text that fits its cell stays at the same device pixel, at scales 1 and
  2, from the first key's pending text, through the open edit (R19), to
  the commit text and the cell the app then sets.

### Part A: tests and documents

- **R22:** Native tests cover:
  - the width rule (R14, R15): an empty text, a text that fits the cell,
    one whose needed width is exactly the cell's, one that grows the
    editor, one whose needed width meets the limit edge exactly and one
    past it, and a cell partly under the vertical scroll bar, which keeps
    the cell's width, clipped, at scales 1 and 2;
  - narrowing back as text is deleted (R14) and the place after a scroll
    (R16);
  - the outline around the grown box and its colors, and no neighbor text
    or grid line inside the box (R17, R18);
  - R19 at scales 1 and 2: the pixel match with a grown editor; a
    `kNumber` cell whose text fits, matching the grid's right-aligned
    drawing; and the same cell's text moving to the text place as it grows
    the editor and back as deleting brings it within; and a last-column
    `kNumber` cell whose needed width passes its width starting at the
    text place and scrolling (R15);
  - a press in the grown part placing the caret, and one on a cell outside
    the box committing and selecting it (R20);
  - R25 in the worker's pending and commit drawing (`grid_view.cc` and its
    picture), at scales 1 and 2: in a `kNumber` and a `kEnd` cell, a
    pending text and a commit text that fit end at the end text place, and
    ones that don't start at the text place; a `kStart` cell's draw as now;
    and `5` typed in a `kNumber` cell then committed draws at the same
    device pixel as the pending text, the open edit, the commit text and
    the set cell, with no jump at open or at commit.

  Spreadsheet's `sheet window` reference, editing `=SUM(A1:A3)`, is
  retaken at scales 1 and 2 showing the editor grown past its cell (adding
  the scale 2 case if it has none, and lengthening the typed formula if it
  fits its cell). Each retaken image is checked by eye against R14, R17
  and R18. `sheet-boxes.txt`, the toolkit's `grid edit` reference and the
  smoke references are retaken only where they change; a smoke step
  changes only if an existing sheet step's picture does.
- **R23:** These say the cell editor grows past its cell, and that a
  right-aligned cell's pending, open and commit texts follow R19's fit rule
  (R25), where they say today that it has the cell's box or covers only
  its cell, that its text scrolls within the cell, that an edit or a
  pending or commit text is left-aligned, or that the outline marks the
  cell: a `Now: grid-editor-follow-ups R<n>` line and change log row at
  grid-cell-editor's Out of scope growth line, R3, R5, R6, R7 and its
  Assumptions line on left-aligned edits; spreadsheet's R19 (the pending
  and commit texts), R20 (presses, by this spec's R20), R21, Tree rules
  (the `field` at the edited cell's box) and Assumptions (the edit
  field's box); toolkit-polish R21; toolkit-demo R24; and each other spec
  place the design finds; the toolkit's `Grid` reference,
  explanation and how-to docs; the display's `docs/reference.md`; and
  Spreadsheet's `docs/explanation.md` and `docs/reference.md`.
- **R26:** A short decision record, at the next free number in
  `docs/adr/`, amends ADR 0043's look line: the cell editor's box grows to
  its text's width up to the limit edge (R14), and a right-aligned cell's
  text follows the fit rule (R19). ADR 0043's Status line says it is
  amended by that record; its decision is not edited.

## Interfaces

The toolkit's public API gains R24's cut function, and nothing else. `Grid`'s
public API, the app interface (`app` version 12) and the scene's tree rules
are unchanged. `GridEditor` and `NodeState` are toolkit internals.

## Quality requirements

None.

## Constraints

- **Build order (the user's):** batch 1: R1 (Part C), R2, R3, R4, R5
  (brief B4, B5, B2, B3); batch 2: R6, R7, R8, R9 (brief B1, B6, B7, B10);
  batch 3: R10, R11, R12 (brief B8, B9, B11); batch 4: Part A, R14 to R23,
  test-first, with R25 and R26 in it. R24 goes in batch 2 with R6. R13 holds at
  the end of batch 3.
- C++23, `-fno-rtti`, `std::expected`, as the toolkit, worker and apps are
  built today.
- ADR 0043 holds: the grid owns its cell editor. Its look line says the
  editor has "the cell's box"; Part A changes that, through R26's
  amending record. ADR 0016: Parts B and C change
  no public API, and add only R24's function.
- ADR 0039: editing stays in the app's process; the worker places and
  draws, the pending and commit texts' alignment in a right-aligned cell
  (R25) included, from what it has.
- Prose uses American spelling; existing identifiers keep theirs.

## Assumptions

- R3 removes `room`, as the brief recommends: every caller passes
  `kNoLimit`, so it limits nothing. Not chosen: feeding in the outbox's
  real room (`kGridMessages`, 6), unless the design finds a limit is meant
  to exist.
- R12's "over 5 lines" sets which nearby lambdas count as long.
- The needed width is measured over the editor's whole text, which is one
  line (spreadsheet R21 starts an edit with each line break as a space).
- Growth is toolkit behavior, so the demo's Collections grid grows too,
  with no change to its page.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-30 | R14, R15, R18, R19, R22, R23, R6, R24, Definitions | Wrote in the answers to Q1 to Q7: grows right to the text's width up to the limit edge, then scrolls; outline around the grown editor; right-aligned text ends at the end text place while it fits; public cut function | User's answers; research/cell-editor-growth.md |
| 2026-12-31 | R25, R22, Out of scope, Constraints | Pending and commit texts in a right-aligned cell follow R19's fit rule, so a number's text doesn't move from the first key through the commit | User's answer to Q8 |
| 2026-12-31 | R14, R15, R19, R20, R22, R23, R24, R25, R26, Definitions | R14's width formula with the cell's width winning; R15 refers to R14's width; R19's first bullet follows the needed width; R20's presses inside and outside the grown box; R22's added cases; R23's wider trigger; R24's no-validation rule; R25's measured text and empty cell; new R26 amending ADR 0043; Needed width defined for any drawn text | Spec review round 1 |
| 2026-12-31 | R8 | The core carries its own edit-place type, mapped to and from `EditPlace` in `SheetWindow`, in place of the toolkit's `EditPlace` | User's answer to design Q1: the core stays free of toolkit types |
| 2026-12-31 | R14, R22 | The needed width is rounded up to a whole device pixel; R22's exact-width cases (a text needing exactly the cell's width, and one meeting the limit edge exactly) are tested | Fix round 1: bug-reviewer 1, spec-reviewer 2 |
