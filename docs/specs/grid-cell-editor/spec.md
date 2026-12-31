# Spec: grid-cell-editor

## Summary

A `Grid` makes and owns the field an edit opens in over a cell, its
**cell editor**, in place of each app making a `TextField` and handing it to
`OpenEdit`. The cell editor looks like the cell it covers: no frame, the
cell's fill and font, and its text exactly where the grid draws the cell's
text. Today, Spreadsheet's edit field is an ordinary field, padded 8 units
in a 24-unit row, so its text hangs below the cell. The grid also keeps the
cell editor and its **linked field** in step itself. The linked field is
what the toolkit calls the grid's "formula bar" today, renamed in every
layer, since a formula bar is a spreadsheet's concept, not a widget's.
Spreadsheet adopts the new `OpenEdit`, and the toolkit demo's Collections
grid opens real edits.

## Scope

**In scope:**

- The toolkit's `Grid`: owning the cell editor, the new `OpenEdit`, the
  look, and keeping the two fields in step.
- Renaming the grid's formula bar to its linked field, through the
  toolkit, the app interface and the scene worker (R16, R17).
- Whatever the scene worker needs to place and draw the cell editor.
- Spreadsheet's window adopting it.
- The toolkit demo's Collections grid handling edits.
- The earlier specs' `Now:` lines, the toolkit's, the display's and
  Spreadsheet's docs, and the tests and reference images.
- A decision record, "The grid owns its cell editor" (R18).

**Out of scope:**

- Growing the cell editor to the right past its cell as its text gets
  longer (Excel, Calc, Sheets, Qt's `QExpandingLineEdit`). This goes in
  `.vibes/ideas/` as a later task.
  Now: grid-editor-follow-ups R14, R15: the cell editor grows right to its
  text's width, up to the limit edge, then scrolls.
- A pluggable editor, such as a delegate or a widget per cell.
- The demo's commit-then-set behavior that draws `210HELLO`: that is
  spreadsheet R19 as written.
- Any change to how cells draw, scroll or select, or to what the grid
  draws in the cell while the edit is in the linked field.
- The whole-grid focus ring, which stays off as toolkit-polish R21 and R55
  left it.
- Every other "bar" that isn't the grid's formula bar: the menu bar's
  window kind (`window-kind` value `bar`, `WindowKind::kBar`) and the
  grid's scroll bars (`kGridBarThickness`, `BarCall`, `bar_x`).
- Spreadsheet's own name for its field: in its code, spec and docs it is
  still the formula bar.

## Definitions

- **Cell editor:** see the glossary. In earlier specs this is Spreadsheet's
  **edit field** (spreadsheet Definitions).
- **Linked field:** see the glossary. In earlier specs this is the grid's
  **formula bar**.
- **Text place:** where the grid draws a cell's left-aligned text:
  `kGridCellPadding`, 4 units, in from the cell's left edge, and centered on
  the cell's height, as `grid_picture.cc` places it.
- **The edit's fields:** the cell editor and the linked field, as in
  spreadsheet R21.

## Requirements

### The grid's cell editor

- **R1:** Each `Grid` makes its cell editor when it is constructed, and
  destroys it with itself. No app makes, sees or places one: `Grid` gives
  no access to it. When a grid is destroyed or leaves its window, its cell
  editor leaves the window with it. A linked field set by `SetLinkedField`
  stays in the window, holding its text.
- **R2:** `OpenEdit(row, column, place, text)` replaces
  `OpenEdit(row, column, field, text)`. It opens in the cell editor when
  `place` is `EditPlace::kCell`, and in the linked field when it is
  `EditPlace::kLinkedField`. Every other rule of spreadsheet's Toolkit API
  for `OpenEdit` is unchanged: the text then the pending text, the
  1,024-byte cut, a press on the linked field during a pending edit opening
  it there, and when it is ignored. It gives `kOutOfRange` for a cell
  outside the grid, for a grid in no window, and for `kLinkedField` with no
  linked field set or one no longer in the grid's window. Nothing opens then.
  A press on the linked field during a pending edit opens the edit there only
  while the linked field is set and in the window; else it opens in the cell
  editor.
- **R3:** The cell editor behaves as spreadsheet R19 to R21 and R34 say of
  the edit field: its keys, commit and cancel, and moves; its 1,024 bytes
  and line breaks; its place over the cell, clipped to the cell area while
  scrolled, even while the app hangs; staying open and focused when
  scrolled out of view; and taking no traversal focus while no edit is
  open in it (toolkit-demo R23). It is hidden while no edit is open over
  the cell, including while the edit is in the linked field.
  Now: grid-editor-follow-ups R14, R16, R20: its place is the cell's left
  edge to its text's width, never less than the cell, and a press in the
  grown part is a press on it.
- **R4:** Typing in the cell editor joins no undo stack, as a field with
  `SetJoinsUndo(false)` today: Super+Z undoes its typing in it
  (text-editor R43, R44). The window's Undo and Redo act as spreadsheet R23
  says.

### The cell editor's look

- **R5:** Over its cell, the cell editor has:
  - the cell's box, as the edit field has today;
  - no border, no corner radius and no focus ring;
  - the fill `grid.fill`;
  - the cell's font, `font.body`, in `text.body`.

  Its text, caret and selection start at the cell's text place. Its text
  shows only between 4 units in from each side edge of the cell, scrolling
  to keep the caret in view, as a field's text does inside its padding.
  It does this whatever the cell's kind: a `kNumber` or `kEnd` cell's edit
  is left-aligned, as Spreadsheet's edit is today.
  Now: grid-editor-follow-ups R14, R15, R19: the box is the cell's left
  edge to the text's width, up to the limit edge, and the text scrolls only
  past it; a `kNumber` or `kEnd` cell's text ends at the end text place
  while it fits the cell, and starts at the text place otherwise.
- **R6:** The cell editor draws its text at the same device pixel,
  across and down, as the grid draws the same text left-aligned in that
  cell, at scales 1 and 2. A native test pins this at both scales for each
  of these:
  - `5` typed on an empty cell: the pending text `5` the grid draws, then
    the edit open holding `5`;
  - F2 on a `kStart` cell showing `hello`, with the edit opened holding
    `hello`: the shown text, then the open edit.

  Now: grid-editor-follow-ups R19, R25: the match extends to a
  right-aligned cell, where the grid ends the text at the end text place,
  and to a grown editor.
- **R7:** While an edit is open over a cell, the grid's ordinary selected
  cell outline marks that cell, drawn as it is with no edit open: wholly
  visible, with neither it nor the grid lines covered by the cell editor's
  fill. It is in `grid.selection` while the cell editor has keyboard focus.
  It is in `grid.selection.inactive` while the linked field has the focus
  or the window isn't active. Nothing else marks the cell, and the grid as
  a whole still draws no focus ring.
  Now: grid-editor-follow-ups R18: the outline goes around the whole grown
  editor.

### The two fields in step

- **R8:** The grid keeps the edit's fields in step while an edit is open
  (spreadsheet R21):
  - When the edit opens, the field it didn't open in is set to the text
    of the one it did.
  - Each change the user makes to either field's text sets the other to
    it, before the next key is applied.
  - When the linked field can't hold a text, it stays as it was.
  - A grid with no linked field keeps nothing in step.

  When the edit ends, the linked field keeps its text until the app sets
  it. What the linked field shows while no edit is open is the app's to
  set.
- **R9:** An `OnEdited` handler the app sets on the linked field still runs
  for each of the user's edits in it. It doesn't run when the grid sets
  the field's text. When the handler replaces the text, the cell editor is
  set to the linked field's text after the handler runs, the replacement.
  `Grid` gains no handler for the edits of an open edit:
  the commit carries its text (`OnCommit`).

### The linked field

- **R16:** The grid's formula bar is renamed its linked field in every
  layer, so no name or comment of the toolkit, the app interface or the
  scene worker calls it a bar or a formula bar:
  - `Grid::SetFormulaBar(TextField&)` becomes
    `Grid::SetLinkedField(TextField&)`, with the same rules.
  - `OnStartEdit` and `OnOpened` give an `EditPlace` in place of
    `bool in_bar`, `kLinkedField` where they gave true. `GridCommit`'s
    comment says the linked field.
  - The toolkit's internals: such as `GridFocus::kBar`, `GridField::kBar`,
    `GridEditor::BarPressed`, `GridInput::BarPress`, `NodeState::Bar`, and
    the `in_bar`, `bar_` and `bar_of_` members.
  - The app interface `app.kdl`: `set-grid`'s field `bar` becomes
    `linked-field`, `grid-draw-pending`'s `in-bar` becomes
    `in-linked-field`, and the comments of `open-edit` and `grid-pointer`
    say the linked field.
  - The scene worker: such as `GridInput::Kind::kBarPress`, the
    `grid_bar` node flag, `WindowScene::BarOf`, and the `in_bar` and `bar`
    members.
- **R17:** The rename changes no behavior and no bytes on the wire: each
  renamed protocol field keeps its type, bounds and place in its message,
  and the interface keeps its version for it. The committed seed corpora
  under `src/services/org.solibre.display/tests/fuzz/corpus/` are
  unchanged, and `make update-fuzz-seeds` writes the same bytes. The
  protocol's generated code is rebuilt from `app.kdl` by the build, and
  nothing generated is committed. The codec, worker, toolkit and
  Spreadsheet tests pass, changed only in the names they use.

### Spreadsheet adopts it

- **R10:** Spreadsheet's document window makes no edit field: the
  `Column` below the toolbar holds only the grid. Spreadsheet links its
  formula bar with `SetLinkedField`, opens each edit with the new
  `OpenEdit`, and keeps neither field in step itself: its `edit_`,
  `Mirror`, `Follow` and both `OnEdited` handlers go. It still sets the
  selected cell's input in the formula bar while no edit is open. Every
  Spreadsheet behavior of spreadsheet R18 to R27, R32 and R49 is
  unchanged. Its tests pass, changed only where they name the field an
  edit opens in or the calls R16 renames.
- **R11:** The `sheet window` reference is retaken, showing the cell
  editor's look. The `sheet-boxes.txt` boxes and the smoke references are
  retaken only where this task changes them. Each retaken image is checked
  by eye against R5 and R7.

### The demo grid edits

- **R12:** The toolkit demo's Collections grid edits its cells, its page
  handling `OnStartEdit`, `OnPending`, `OnCommit` and `OnClear` itself:
  - F2 or a press of count 2 opens an edit over the cell, holding its
    shown text.
  - Typing on a cell opens an edit holding the typed text.
  - A commit sets the cell's shown text to the committed text. When
    `after_input` is set, that is the cell's shown text followed by the
    commit's text.
  - The text is cut at 256 bytes on a character boundary, and set as
    `kNumber` when it is in Number syntax (spreadsheet Definitions),
    otherwise `kStart`. An empty text clears the cell.
  - Escape's cancel leaves the cell as it was.
  - BackSpace or Delete, with no edit open or pending, clears the cell
    (`OnClear`), as spreadsheet R22 does.

  The grid has no linked field. `Grid` gets no default for an app that
  sets none of these handlers.

### Tests and documents

- **R13:** A new toolkit reference case, `grid edit`, draws a grid 400 ×
  240 at scales 1 and 2. It has an edit open over a `kStart` cell holding
  `hello`, caret after it, the cell editor focused. Native tests cover
  R1 to R4, R8, R9 and R16 against the toolkit's fake worker, R6 as it
  says, and R12 against the demo's page. A native worker test pins R7's
  outline color: `grid.selection` while the cell editor has focus, and
  `grid.selection.inactive` while the linked field has it and while the
  window isn't active.
- **R14:** Each of these earlier spec places gains a
  `Now: grid-cell-editor R<n>` line and a change log row in its spec,
  naming the cell editor the grid owns, the new `OpenEdit`, the linked
  field, or the demo grid's edits:
  - spreadsheet's Definitions (Edit field), R19, R20, R21, R34, R46's
    `sheet-window` line (its edit field "focused and ringed"), Toolkit
    API (`Grid` row), Scene nodes `grid` row (`bar`), Document window
    (`SetFormulaBar`) and Reference cases (`sheet window`);
  - toolkit-demo's R23 line on a grid's edit field, R24 (a grid's cell
    editor draws no ring; the cell outline marks it, R7), and its Scene
    nodes `grid` entry (its open edit's `field` node);
  - toolkit-polish R21 and R22 (the outline's color follows the cell
    editor's focus too, R7);
  - toolkit-showcase's Demo window Collections row;
  - each other place the design finds that names the grid's formula bar
    or the app's edit field, such as file-tracking's spec and change log
    and spreadsheet's Limits rows on the edit field's 1,024 bytes.
- **R15:** The toolkit's `Grid` reference, explanation and how-to docs,
  the display's `docs/reference.md`, and Spreadsheet's
  `docs/explanation.md` and `docs/reference.md`, describe the cell editor
  where they describe the edit field today, and the linked field where
  they describe the grid's formula bar. Spreadsheet's docs may still call
  its own field the formula bar, saying it is the grid's linked field.
- **R18:** A new decision record, "The grid owns its cell editor", at the
  next free number in `docs/adr/` (0043 unless another task took it),
  records: the change to the toolkit's public API under ADR 0016 (one
  in-tree caller, no ABI released); the cell look (R5, R7); the grid
  keeping the edit's fields in step (R8, Q2); and the rename to the
  linked field (R16, Q4). ADR 0018 is left unamended, since `Grid` gets no
  default commit (Q1).

## Interfaces

`Grid` (`<solibre/toolkit/grid.h>`), its changed calls:

```cpp
/// Where an edit of a grid's cell is open or starts.
enum class EditPlace : std::uint8_t { kCell, kLinkedField };

/// Sets the field linked to the grid. `kOutOfRange` for a field outside the
/// grid's window.
[[nodiscard]] std::expected<void, Error> SetLinkedField(TextField &field);
/// Opens an edit of the cell in the grid's cell editor or its linked field,
/// ...
[[nodiscard]] std::expected<void, Error> OpenEdit(std::uint32_t row,
                                                  std::uint32_t column,
                                                  EditPlace place,
                                                  std::string_view text);
void OnStartEdit(std::function<void(Cell cell, EditPlace place)> handler);
void OnOpened(std::function<void(Cell cell, EditPlace place)> handler);
```

`grid.h` no longer needs `TextField` for `OpenEdit`, but `SetLinkedField`
still takes one. Every other call is unchanged.

If the design changes a message or node of the app interface beyond R16's
renames, it goes up one version, keeping the earlier version's messages
(toolkit-showcase, App interface). A widened tree rule with no message
change, such as a `grid` node holding one `field` child, keeps the version:
the `app` interface stays at version 12.

## Quality requirements

None.

## Constraints

- C++23, `-fno-rtti`, `std::expected`, as the toolkit and its apps are
  built today.
- The toolkit is a public library: a public library promises a stable ABI
  (ADR 0016). This changes `Grid`'s public API. Spreadsheet is its one
  caller in the tree, and no ABI has been released yet.
- ADR 0018: the grid never knows a cell's input, so an app still gives the
  text an edit opens with. This task keeps it whole (Q1).
- ADR 0039: the cell editor's editing and undo stay in the app's process.
  The worker draws and places.
- ADR 0035: reusable widgets and behaviors go in the toolkit.
- Prose uses American spelling. Existing identifiers and theme names keep
  their spelling.

## Assumptions

- **Decided (Q1):** the demo handles its own edit events (R12), and `Grid`
  gets no default commit, so ADR 0018 stays whole and `Grid` stays a view:
  a later shared value model can sit above it and do this glue for any
  app. Not chosen: a default that opens with the shown text and commits
  into it.
- **Decided (Q2):** the grid keeps the edit's fields in step (R8, R9), and
  Spreadsheet's own code for it goes (R10). Not chosen: an `OnEdited`-style
  `Grid` handler, with each app keeping the two in step.
- **Decided (Q3):** the grid's ordinary selected cell outline alone marks
  the edited cell (R7), as Excel keeps its normal active-cell border. Not
  chosen: a distinct heavier edit-mode border, like a macOS focus ring.
- **Decided (Q4):** the formula bar is renamed the linked field in every
  layer below Spreadsheet (R16, R17), as Qt's `QDataWidgetMapper` links
  outside widgets to a view's current item under a general name.
- `EditPlace` replaces each `bool in_bar` of the public API. Inside the
  protocol and the worker the flags may stay booleans, renamed, so the
  wire is unchanged (R17).
- The cell editor keeps the edit field's accessibility today: role
  `text-field`, with no label.
- Edits are left-aligned whatever the cell's kind (R5), as Spreadsheet's
  edits are today and as other spreadsheets edit.
  Now: grid-editor-follow-ups R19, R25: a right-aligned cell's edit follows
  the fit rule, ending at the end text place while its text fits the cell.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-30 | Interfaces | A widened tree rule with no message change keeps the `app` interface at version 12. | The user's answer to the design's open question on the interface's version. |
| 2026-12-30 | R2 | A linked field taken out of the window is no place for `OpenEdit`, which gives `kOutOfRange`; a pending linked-field press then opens in the cell editor | Review: the toolkit and the worker disagreed about which field held the edit, so typing went to a detached field |
| 2026-12-31 | Out of scope (growth), R3, R5, R6, R7, Assumptions | `Now: grid-editor-follow-ups` lines: the cell editor grows to its text's width up to the limit edge, a right-aligned cell's text follows the fit rule, and the outline goes around the grown editor | grid-editor-follow-ups R23 |
