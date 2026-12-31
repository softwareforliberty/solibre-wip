# Design: spreadsheet

## Kind of software

Kinds and conventions as in text-editor's and system-settings' designs,
which this design extends:

- **OS components** (the OS components guide): the scene worker and the
  display core stay pure cores with thin edges and one single-threaded loop
  each.
- **System libraries** (the Libraries guide): the toolkit's `Grid`,
  dialogs and document layer, behind its public headers and export list.
- **Spreadsheet,** under the Desktop applications guide at the scale of a
  small app, as Text Editor: a pure core (the sheet, formulas,
  CSV) with ports, views that wire widgets to it, no `sys/` of its own
  (the toolkit's document layer reads and writes files), and `main.cc`.
- **Build tooling and tests:** the Makefile, protogen's schemas, the gates,
  the audit's harnesses and measurement, and the smoke test.

`<D>` is `src/services/org.solibre.display`; `<C>` and `<W>` are its
`display-core/` and `display-worker/`; `<K>` is
`src/libraries/org.solibre.toolkit`; `<F>` is
`src/applications/org.solibre.files`; `<TE>` is
`src/applications/org.solibre.text-editor`; `<SP>` is
`src/applications/org.solibre.spreadsheet`; `<DL>` was
`src/libraries/org.solibre.documents`, the dropped library.

## Approach

**The sheet is the app's; the grid shows texts**
([0018](../../adr/0018-a-grid-shows-texts-the-sheet-is-the-apps.md)).
Spreadsheet's pure core holds every cell's input, parsed formula, value and
dependencies; `Grid` and the worker hold only each cell's shown text and
kind (R25, R33). A recalculation gives the cells whose shown text changed,
and the sheet window sets just those. This answers the brief's first
question: no model type enters the toolkit now; a shared model layer can
later sit above `Grid` and feed `SetCell`.

**The worker fits numbers**
([0019](../../adr/0019-the-scene-worker-fits-a-number-to-its-cell.md)).
R15 needs the width of text in `font.body`, which only the worker knows. A
number cell's shown text is the value's shortest round-trip digits
(`std::to_chars`, source: research/libcxx-charconv-double.md), of the kind
`number`; the worker's `number_fit` rounds those digits, half away from
zero, to the most of at most 15 that fit, as R15 says, and draws `###`
when none does.

**Reading numbers.** libc++ has no floating-point `from_chars` (source:
research/libcxx-charconv-double.md). `number_syntax` scans Number syntax
itself, then gives the checked bytes, copied into a bounded buffer, to
`std::strtod`, which rounds to nearest. The program never calls
`setlocale`, so it runs in the `C` locale and `.` is the decimal point.
Not chosen: vendoring fast_float, a new dependency for one call; a parser
of our own, whose correct rounding needs big-number arithmetic.

**Recalculation.** `Sheet` keeps each formula's references and ranges as
written, per cell (Scope). Dependents are found through a `DependencyIndex`:
for a single reference, a list per cell; for a range, a segment tree over
the 1,000 rows of each column it covers, so a range costs its columns and a
few nodes each, never its cells. A change gathers the affected cells by an
explicit stack over dependents, then runs an iterative Tarjan over them,
which gives their strongly connected components in dependency order: a
component of more than one cell, or a cell referring to itself, is a cycle,
each cell `#CYCLE!` (R8); every other cell is evaluated once, after its
precedents (R10). Opening runs the same over every cell (R11). Nothing
recurses per cell (R12); the parser recurses only through brackets and
calls, at most 64 deep (R3), reading operator chains and unary minus in
loops, and gives a postfix form; the evaluator runs that form over a
stack of at most 600 values, `IF` a jump pair taking one branch, with no
recursion, a formula needing more being `#ERROR!`. `Sheet` counts its
range cells; a formula past the limit is `#ERROR!`, enters no index and
references no cell, so it is in no cycle (R3); `Commit`'s shortcut for an
unchanged input is skipped for such a cell, which is checked again; and finding dependents and
evaluating each read at most 2,000,000 range cells a change, the reader
entries a cell's tree path holds summing to its readers' range cells.

**Memory a sheet can't hold**
([0020](../../adr/0020-a-sheet-allocates-through-a-port-and-stages-each-change.md)).
Every allocation of a sheet goes through a `SheetMemory` port, into the
core's own small containers, never a `std::` container, which would abort
on failure under `-fno-exceptions`. A change builds its new cell data and
every recalculated value aside, then swaps them in, so a failure at any
step changes nothing (R49). A shown text is built in a fixed 256-byte
buffer, a number's digits in a `char[32]`, so `ShownAt` allocates
nothing. The worker's `GridCells` and the toolkit's `GridCopy` hold cell
texts the same way, through `scene::RopeAllocator`, never a `std::`
container, and `GridCopy::Set` gives `kNoMemory`.

Now: toolkit-parts R58, R54: the port is the toolkit's `MemoryPort` in
`<solibre/toolkit/memory.h>`, with `FallibleVector`, `FallibleText` and
`FallibleArray` (`sheet_memory.h` is gone, and `Allocate` gives an
`std::optional`); `GridCopy` takes its texts through a rope over that port
(`core/rope_memory.h`). `Sheet::Commit` and `Clear` are `Prepare` and
`Swap`: a change is built aside as a `PreparedChange`, which a swap puts in
and a second swap takes out again, taking no memory.

**The grid in the worker.** Each `grid` node has a `GridEditor` (the
selection, the pending edit, commit texts drawn until the app sets their
cells, the open edit and the event serials) and a `GridView` (two
`Scroller`s, one per axis, the shown cells, the edit field's place). Keys
and presses reach the editor through `Interaction`; it answers with
`GridEvent`s for the app, focus changes and reveals; a press changes the
focus only through them. The worker ends an open edit itself on R20's
keys and presses. Each event names its cell and takes the grid's next
serial; the app's `select-cell` and `open-edit` carry the serial it
has seen, and the worker ignores them as the Toolkit API says, by keeping
the serial of the latest move, edit start, pending change and drop;
`open-edit` names its cell, ignored too when the selection isn't it. The
open edit's field is an ordinary `field` node the app keeps after the grid
always; `frame` overrides its box and clip with `GridView::EditFieldBox`,
the edited cell's box moved by the grid's scroll and clipped to its cell
area, before its text is laid out, and the worker draws it, and lets it
take presses, only while an edit is open in it (R21).
Now: grid-editor-follow-ups R9, R14: `GridView::CellEditorBox` places it, on
a box grown right to its text's width up to the limit edge, and the
clip stays the cell area.

**Cell sets.** The toolkit sends one turn's changed cells of a grid as one
group of `set-cells`, at most 256 cells each, in that turn's transaction,
and keeps one group outstanding per grid, the next waiting until
`cells-set` or `cells-refused` answers it, as text areas keep one set
(text-editor's design). The worker holds a group whole or not at all.
It keeps the group as each `set-cells` arrives in a `GridGroup`, its
cells and texts through the grid's `RopeAllocator`, never a `std::`
container; an allocation failing on receipt marks the group refused,
so the commit answers `cells-refused` and changes nothing. At the
commit `GridCells::Apply` takes the group's texts as they are, reserving
only the table's room first, then applies it in place to the grid's one
`GridCells`, its cost the group's, never the grid's. The one exception
is a `set-grid` that shrinks the grid: on receipt it drops the group's
cells past the new size, and at the commit, before the group, the table
is cut to the smallest rows and columns set in the transaction by
`GridCells::Resize`, at the cost of the table, allocating nothing. A set's
texts go inline, at most 8,192 bytes, the toolkit ending a set at 256
cells or 8,192 bytes. The worker checks each set on receipt: each cell
in the grid, each cell's text valid UTF-8 (`scene::IsText`), and each
`number` cell's a finite number in Number syntax.

**UI parts apps share are the toolkit's**
([0021](../../adr/0021-ui-parts-apps-share-go-in-the-toolkit.md)). Each
new widget or behavior is placed by [Toolkit or app](#toolkit-or-app).

**Documents are a toolkit layer**
([0022](../../adr/0022-documents-are-a-toolkit-layer-modeled-on-appkit.md),
R51 to R53). The toolkit gains, as `NSDocument` and
`NSDocumentController` split the work: `Document`, the app's subclass for
its content (read bytes, show its window, write chunks, settle an open
edit, undo calls), which tells the controller back through its own base
calls (`SetEdited`, `UndoChanged`, `Refused`); `DocumentController`, which
carries out a pure `DocumentState` (the documents, untitled names,
titles, the focused document, Save, Save As, close and quit, the alerts,
`kSettle`) and builds the `File` menu and, when asked, the `Edit` menu;
the dialogs it shows its alerts with; and the safe reading and saving
edge in the toolkit's `sys/`. It is written for the toolkit, from
text-editor's spec and the toolkit's own types; Text Editor keeps its
copy, unchanged, until it moves onto the layer (spec Assumptions). The
Save and Open windows come through the `FileChoosers` port: Spreadsheet's
`file_chooser` view fills it over Files' `browse/`, compiled into
Spreadsheet as Text Editor's `file_dialog` is, until
`org.solibre.file-chooser` fills it for every app.

Now: file-libraries R8, R9: Files' `browse/` folder is gone. Its code is the
file-operations and file-chooser libraries
(`src/libraries/org.solibre.file-operations/` and
`src/libraries/org.solibre.file-chooser/`), which Files, Text Editor and
Spreadsheet name through entry-point headers only; read each `browse/` below
as that library.

Unattended decisions, each with what wasn't chosen:

- **A commit says whether it follows the input.** `OnCommit` gives a
  `GridCommit {text, after_input}`: `after_input` is true for a pending
  edit started by F2, a press of count 2 or the formula bar that a move
  ended before it opened, whose committed text is the cell's input then
  `text`; the app composes it, as only it holds inputs (R25). The spec's
  Toolkit API gains this. Not chosen: the toolkit composing it from
  `OpenEdit`'s last text, which works only if the app always calls
  `OpenEdit` first; the worker holding inputs, against R25.
- **A number cell is a kind.** `SetCell`'s alignment is a `CellKind`:
  `kStart`, `kEnd` or `kNumber`, the last drawn at the end and fitted by
  R15; `SetCell` with `kNumber` and a shown text that isn't a finite number
  in Number syntax gives `kTextInvalid`. Not chosen: a separate
  `SetNumber`, a call the spec doesn't list.
- **Kept grid events are bounded.** The outbox keeps every grid event in
  order, coalescing a pending text or a selection move with the one kept
  just before it for the same grid; at 4,096 kept, the grid takes no key
  or press that would add one, as a full field takes no text, until the app
  reads. Not chosen: no bound, which a stopped app lets grow without end;
  dropping events, against R19.
- **Pending text is at most 1,024 bytes,** a field's limit; typing past it
  is not taken, and `OpenEdit` cuts its text and the pending text at 1,024
  bytes on a character boundary. Not chosen: an unbounded pending text no
  field can hold.
- **A group of cell sets is whole.** The worker refuses a group it can't
  hold whole, so each set in it changes nothing (R33). Not chosen: answers
  per set, which a hung app's outbox must keep without bound.
- **`worker.kdl` stays at version 6.** The core keeps each found app's
  formats and routes `open-document` itself; nothing in the worker reads
  them, so `worker` carries none and isn't bumped. Not chosen: a format
  on `open`, which no app reads; a version 7 with no change behind it.
- **The sheet's undo is its own; the toolkit wires the menu.** `SheetUndo`
  keeps a cell's inputs before and after, through `SheetMemory`, each step
  built aside before the sheet changes (ADR 0020); `SheetDocument`
  answers `Document`'s undo calls from it, and the toolkit's `Edit` menu
  enables and picks them for the focused document (ADR 0022). The
  worker's `UndoHistory` is about carets and merged typing inside one
  text, and an app can't link the display's code. Not chosen: moving
  `UndoHistory` into a library for a different job; a toolkit `UndoStack`
  under `SheetUndo`, allocating outside `SheetMemory`, its clean mark not
  R27's edited, and in a pure core that names no toolkit header.
- **Commit first.** The toolkit's `DocumentState` holds the Save, Save As,
  close or quit waiting on a commit: it gives `kSettle` for the document,
  a quit's walk for each document before reaching it, and goes on at
  `Settled(doc, true)` or drops the action at `Settled(doc, false)`
  (R27). `DocumentController` carries out `kSettle` by
  `Document::Settle(done)`, which always answers once, from the
  loop, never inside the call: Spreadsheet's `EditFlow` answers true at
  once with no edit open, or once it knows an asked `OpenEdit` was
  ignored (a move or drop it hadn't seen when asking, or an event on
  another cell, arrives before any `opened`), else after `EndEdit` at the commit or cancel; a commit it
  can't hold answers false (R49). While an action waits on a document, a
  Save, Save As or Close of it is ignored, the wait lasting a turn or
  two, and a Quit, the user's or the system's, is held and starts its
  walk when the wait ends, whichever way. Every action `EditFlow` asks
  of the window is answered on every failure path, so no wait outlives
  one. Not chosen: writing the sheet without the open edit; the wait in
  `DocumentController` (the spike's `AfterSettling`), outside the state's
  pure tests; dropping a second request, which loses a system quit.

### Toolkit or app

Each new widget or behavior, placed by ADR 0021's test: AppKit (A),
Windows (W), Qt (Q) and SerenityOS LibGUI (S), as
`.vibes/spreadsheet/research/stock-widgets.md` found them.

| Piece | Goes in | Why |
| --- | --- | --- |
| `Dialog`, `PromptDialog`, `MessageDialog` | toolkit, `dialog.h` | stock in all four: A `NSAlert`, W `TaskDialog`/`ContentDialog`, Q `QMessageBox`, S `GUI::MessageBox` |
| The open documents, untitled names, edited titles, save changes on close and quit | toolkit, `document.h`, `core/document_state` | A `NSDocument`, `NSDocumentController`; Q `windowModified`, S `Window::set_modified` and `ask_about_unsaved_changes` |
| `File` menu (New, Open…, Close Window, Save, Save As…) | toolkit, `DocumentController` | A's first-responder actions; S `CommonActions`; W's command kinds |
| `Edit` menu's Undo and Redo on the focused document | toolkit, `DocumentController`, over `Document`'s undo calls | A routes `undo:` to the document's `undoManager`; Q `QUndoGroup`'s active stack; S `CommonActions` |
| Safe reading and saving, the read limit, the UTF-8 and NUL check | toolkit, `document_files.h`, `sys/document_files` | A `NSDocument` saves safely itself; the check feeds Not text, the layer's alert |
| The undo steps | app, `SheetUndo` | A's `NSUndoManager` is Foundation's, not AppKit's; Q's and S's stacks can't fail, ours must stage through `SheetMemory` (ADR 0020); edited isn't a clean mark (R27); a toolkit stack waits for a second app (ADR 0022) |
| Save and Open windows | app's `file_chooser` now, over Files' `browse/`; `org.solibre.file-chooser` later; the toolkit holds the `FileChoosers` port | stock in all four (A `NSSavePanel`, W `IFileSaveDialog`, Q `QFileDialog`, S `GUI::FilePicker`), but ours show Files' list, above the toolkit |
| `Grid`: selection, in-place editing, headers, scrolling | toolkit (built) | A `NSTableView`, Q `QTableView`, S `GUI::TableView` |
| Fitting a number to its cell | worker, part of `Grid` (ADR 0019) | none of the four; only the worker knows widths |
| Mirroring the edit between its cell and the formula bar | `Grid` (built): `SetFormulaBar`, `OpenEdit` | none of the four ships it; ours is inside the grid already |
| Formula bar and address box | app, `sheet_window`, from `TextField` and `Label` | Q's and S's spreadsheets build both in the app |
| The sheet window's layout | app, `sheet_window` | an app's own window |
| Sheet content, CSV, formulas | app, `core/`, `SheetDocument` | content is the `NSDocument` subclass's |

## Components

### Documents

- **Job:** R1 (the first commit), R50, R39, R40, R41, R44.
- **Interface:** gui.md (R1, R50); the README; `<SP>/docs/`; the
  toolkit's `Doxyfile` and pages (`Grid`, the dialogs, the document layer
  and a how-to for a document app); the display's and Files' pages;
  `docs/README.md`; each `Now: spreadsheet R<n>` line and change log row of
  R44, in the commit of the part each describes; `docs/README.md`'s list
  of decision records gains 0018 to 0022; the README's layout
  section names `<SP>` with its `docs/` (R39). Besides R44's
  list, the design adds: scene-workers R6 (the outbox keeps grid events,
  Approach); toolkit-demo R54 (a new session sends every cell again), R34
  and its Limits row of kept messages (grid events kept, at most 4,096,
  and the newest `cells-set` or `cells-refused` of each grid); desktop R5
  (`opens` a list, R31) and its Edition layout (Spreadsheet's entries,
  its tile the dock's second, System Settings' now third); text-editor's
  design (a change log row: Files' Entry points now also for `<SP>`'s
  `file_chooser` and tests, compiled into Spreadsheet as into Text
  Editor); and desktop's design change log (`app-include` over `<SP>`).

### Schemas: `<D>/protocol/`

- **Job:** the App interface's wire.
- **Interface:** `app.kdl` version 7: `node-kind` gains `grid` 10; enum
  `cell-kind` (`start`, `end`, `number`); enum `grid-event-kind`
  (`selected`, `start-edit`, `pending`, `dropped`, `opened`, `committed`,
  `cancelled`, `cleared`); struct `grid-cell` (`row` max 999,999, `column`
  max 1,023, `kind`, `bytes` max 256). `worker.kdl` unchanged, version 6
  (Approach).

  | Message | From | Fields |
  | --- | --- | --- |
  | `set-grid` | app | `item`, `container`, `rows` 1 to 1,000,000, `columns` 1 to 1,024, `enabled`, `bar` (a `field` node, or -1) |
  | `set-cells` | app | `cells` (list of `grid-cell`, max 256), `texts` (max 8,192) |
  | `select-cell` | app | `row`, `column` (Now: file-tracking R39: `seen` is gone) |
  | `open-edit` | app | `row`, `column`, `field`, `text` (max 1,024) (Now: file-tracking R39: `seen` is gone) |
  | `end-edit` | app | none |
  | `grid-event` | worker | `serial`, `kind`, `row`, `column`, `in-bar`, `after-input`, `text` (max 1,024) |
  | `cells-set`, `cells-refused` | worker | none |

  Each also has `window` and `node`.

### Scene rules: `<D>/scene/`

- **Job:** the `grid` tree rules, role and limits; the grid's geometry.
- **Interface:** `rules.h`: a `grid`'s parent rules are a field's; one per
  window; its `bar` and an `open-edit`'s `field` are `field` nodes of its
  window, and a grid message's `node` a grid, else a protocol error, each
  checked on receipt against the pending tree. Roles gain `grid`. `limits.h`: Limits'
  rows, and `kMaxKeptGridEvents` 4,096. `grid_geometry.h` (new, pure):
  columns 100 units, rows 24, row headers 48 wide, column headers 24 high;
  `CellBox(row, column)`, `CellAt(point) -> cell, header or none`,
  `ColumnName(column)` (`A` to `Z`, then `AA`).
- **Entry points:** as now, and `grid_geometry.h`.

### Drawing and themes: `<D>/drawing/`, `<D>/themes/`

- **Job:** R35.
- **Interface:** `theme`'s required roles gain Theme additions;
  `solibre.kdl` maps `grid.fill` to `input`, `grid.line` to `line`,
  `grid.header.fill` to `panel`, `grid.header.text` to `ink-soft`,
  `grid.header.selected` to `selection`, `grid.selection` to `accent`,
  `grid.fill.disabled` to `surface`.

### Scene worker core: `<W>/core/`

- **Job:** R13 to R24's worker side, R33's worker side, R34.
- **Depends on:** as now; `scene/grid_geometry.h`.
- **Interface:**
  - `grid_cells` (new, pure): `GridGroup`, a transaction's pending cell
    sets, kept through a `RopeAllocator` as they arrive: `Add(set) ->
    bool`, false marking it refused; `DropPast(rows, columns)`.
    `GridCells`, the shown text and kind of each set cell, sparse, through
    the same `RopeAllocator`, given when it is made: `Apply(GridGroup &)
    -> bool`, whole or nothing, taking the group's texts and allocating
    only the table's growth; `Resize(rows, columns)`, dropping cells past
    it in place, allocating nothing; `At(cell)`.
  - `number_fit` (new, pure): `FitNumber(digits, width, measure) ->
    std::string`, R15 over the shortest digits; `measure` gives a text's
    width in `font.body`.
  - `grid_editor` (new, pure): `GridEditor`: `Key(GridKey, text, room)`,
    `Press(CellAt result, count, room)`, `BarPressed(room)`,
    `EditKey(GridKey, room)` (R20's keys on the open edit's focused field,
    with its text), `FieldPressed(field, room)`, `Select(cell, seen)`,
    `OpenEdit(cell, field, text, seen) -> std::optional<OpenedEdit>`,
    `EndEdit(text)`, `CellsSet(cells)` (dropping their commit texts),
    `Resize`; `room` is the number of grid events `AppOutbox` can keep,
    which `window_scene` asks before each call, a key or press that would
    add more events than `room` (a move ending a pending edit adds two,
    commit then selection) taking no effect; each giving `GridEffects`: `GridEvent`s, a focus change, a
    reveal. `Selected()`, `Pending()`, `CommitText(cell)`, `OpenField()`.
  - `grid_view` (new, pure): `GridView`, one per grid: its `Scroller`s for
    x (a scroll's `dx`) and y; `CellArea(box)`; `Reveal(cell)` (R17);
    `Shown(box, now) -> GridShown`, the shown rows, columns, headers,
    texts (pending and commit texts over the cells' own, an `after_input`
    commit's as the shown text then its text (R19), numbers through
    `FitNumber`), selection and bars; `EditFieldBox(cell, now)`, the
    cell's box moved and clipped (R21). Now: grid-editor-follow-ups R9,
    R14: `CellEditorBox`, whose box grows to the text's width.
  - `scene_tree`: the `grid` kind and its `GridProps` (`container`, rows,
    columns, enabled, bar); `set-grid`, a shrink as Approach says;
    `set-cells` checked on receipt (Approach), kept in the grid's
    `GridGroup` and applied at commit as one group per grid into the
    grid's `GridCells`; `SceneTrees` alone owns both, making them with its
    own `RopeAllocator` when it creates the grid node, the pending and
    committed copies of the node sharing them, and changes the table only
    at the commit; `select-cell`, `open-edit` and `end-edit` checked on receipt
    and kept in order, each, as each `set-cells`, one pending change; the
    group's answer.
  - `interaction`: a grid is a control and a scroll target, both ways; a
    press on it goes to `GridEditor`, the focus moving only as its
    `GridEffects` say, so one that changes nothing while editing leaves
    it in the edit's field; a focused grid's keys (R34) and
    the open edit's fields' R20 keys go to it, never as `key`, traversal or
    `submitted`; a press on the bar with no edit open is `BarPressed`; the
    arrow over a grid; the hidden edit field takes no press, and no focus
    by traversal while no edit is open in it.
  - `focus`: a window's first focus is its first grid (R34).
  - `layout`, `frame`, `scene_draw`: a grid's box as a box's; its cells
    from `GridView::Shown`; the open edit's field at `EditFieldBox`,
    whatever its layout box (Approach).
  - `window_scene`: owns each grid's `GridEditor` and `GridView`, applies
    `GridEffects`, drops them with the node; `TakeGridEvents()`.
  - `app_outbox`: grid events kept in the one queue in order, coalesced and
    bounded (Approach), `GridRoom()`, the count it can still keep; the newest
    `cells-set` or `cells-refused` of each grid.
  - `app_role`, `worker`: the new messages to and from the trees.
- **Entry points:** as now: each header in `<W>/core/`, by `core/<name>.h`.

### Display core: `<C>/core/`

- **Job:** R31.
- **Interface:** `manifest`: `opens`, a list of `text` and `csv` (Manifest),
  as a `DocumentFormats` set, else `invalid opens`; `found_apps`:
  `FoundApp::opens`; `document_format.h` (new): `FormatOf(path)`, `csv`
  when the last segment ends in `.csv` in any case, else `text`;
  `app_model`: `Opener(DocumentFormat)`; `app_sessions`:
  `OpenDocument(path, now)` asks `Opener(FormatOf(path))`, the rest as
  now.
- **Entry points:** as now, and `document_format.h`.

### Toolkit: `<K>/`

- **Job:** R33, R34's app side, R49's toolkit side; R51 to R53; R23, R26,
  R27, R29 and R32's document flow.
- **Depends on:** as now; `core/` on `scene/grid_geometry.h`; `sys/` on
  libc for files. Nothing of an app's or of Files'.
- **Interface:**
  - Public: `grid.h` (new): `Grid(Application &)` as the Toolkit API, with
    `CellKind` and `GridCommit` (Approach); `error.h` gains `kTooLong` (a
    shown text over 256 bytes) and `kLimit` (a second grid in a window),
    as the spec names them; `types.h` gains `Cell {row, column}`;
    `toolkit.h` includes `grid.h` and the four headers below.
  - Public, new: `dialog.h` (`Dialog`, `PromptDialog`, `MessageDialog`, as
    the Toolkit API); `types.h` also gains `FileId`, `ReadFailure` and
    `Refusal`, which `core/document_state` names as it names `types.h`;
    `document_files.h` (`FileBytes`, `TextChunks`, the `DocumentFiles`
    port, `SystemDocumentFiles(most_bytes)`, `IsText(bytes)`);
    `file_chooser.h` (`FileChoosers`, `FileChooser`, `ChooserAnswers`);
    `document.h` (`Document`, `DocumentOptions`, `DocumentController`;
    its `DocId` and focused document stay inside `api/document.cc`). Each class with out-of-line members
    and each free function carries `SOLIBRE_TOOLKIT_EXPORT`; the ports are
    abstract with inline members only.
  - `core/document_state` (new, pure): `DocumentState`, text-editor R19 to
    R28's flow over generic content: `Start`, `Reopen`, `New`, `Open`,
    `ReadDone(path, std::variant<FileId, ReadFailure, Refusal>)`,
    `ContentRefused`, `Focused`, `Edited`, `Save`, `SaveAs`, `SaveChosen`,
    `Written`, `Close`, `Gone`, `Quit`, `OpenWindow`, `OpenChosen`,
    `Pressed`, `Escaped`, `Settled(doc, bool)`, each giving `Effects`
    (`kRead`, `kShowDocument`, `kRaiseDocument`, `kCloseDocument`,
    `kRetitle`, `kShowSave`, `kShowOpen`, `kShowAlert`, `kCloseDialog`,
    `kRaiseDialog`, `kSettle`, `kWrite`, `kQuit`); alerts gain `kTooBig`;
    `Menu()` the `File` items enabled; titles, display names and the Save
    window's name and extension from `DocumentOptions`' texts.
  - `sys/document_files` (new): `SysDocumentFiles`, reading with no
    symlink followed in the last segment and no FIFO waited on, at most
    `most_bytes`, and saving whole through a temporary file renamed over
    the old, keeping its permission bits, a `write` of 0 on a non-empty
    chunk `EIO`; `file_calls.h`, the system calls a test replaces;
    `SystemDocumentFiles` defined here, naming the public
    `document_files.h` (Boundary rules).
  - `api/dialog.cc`: the dialogs' windows, built of `Label`, `Button`,
    `Row` and `Column`; each dialog object held with its own window's
    `detail::WindowNode`, so the `Application` owns no second kind of
    object; tied to its owner through an internal close observer on the
    owner's `detail::WindowNode`, fired on every close, `Window::Close()`
    included, never through `Window::OnClose`, which stays the app's or
    the controller's; answers posted after the window closes.
  - `api/document.cc`: `DocumentController` carrying out `DocumentState`'s
    effects in order (as `EditorMain` did), owning each `Document` and its
    window's close and focus handlers, the `File` and `Edit` menus, the
    dialogs and the `FileChooser`s; `Document`'s base calls; `IsText`,
    through a `core/` call over the UTF-8 check `core/` already uses for
    text areas (`scene::IsText`), with a scan for NUL. The controller
    gives the app no handle to its `Edit` menu now; the text clipboard
    run adds one (such as `EditMenu() -> Menu &`) for Cut, Copy and
    Paste.
  - `core/grid_copy` (new, pure): `GridCopy`, one per grid: the cells as
    the app set them, through a `RopeAllocator`; the changed cells since
    the last group; the outstanding group's cells;
    `Set(cell, text, kind) -> std::expected<void, Error>`, every call
    marking its cell changed, an equal text and kind included (R19's
    drawn commit text is dropped only by a set), `kNoMemory` changing
    nothing, `kTextInvalid` for text that isn't UTF-8;
    `TakeGroup() -> std::expected<std::optional<CellGroup>, Error>`, a
    set ending at 256 cells or 8,192 bytes of text, none when nothing
    changed, `kNoMemory` sending nothing and keeping the cells changed, so
    the next group carries them, `dispatch` then calling the grid's
    `OnRefused(kNoMemory)` as for `cells-refused` (spec R33, R49);
    `Answered(refused)`, a refusal marking the group's cells changed again,
    so the next group carries them as the app last set them (R33, R49);
    `Replay()`, marking every cell changed by a flag, allocating nothing,
    so the next group carries them all (R33's new session).
  - `core/node_state`, `core/dispatch`: a grid's last serial seen, its
    selection as last heard and its window's grid count, counted where
    `CheckJoinLimits` counts a join's other limits; `grid-event`,
    `cells-set` and `cells-refused` to the grid's handlers, in order, an
    event whose cell is outside the grid's size dropped after its serial
    is recorded as seen.
  - `core/looks`: the `Grid` default look; the role `grid`; the dialogs'
    look (420 × 160, `font.body`, buttons aligned `end`).
- **Entry points:** as now, and `grid.h`, `dialog.h`, `document.h`,
  `document_files.h` and `file_chooser.h`; its tests also
  `core/document_state.h` and `sys/document_files.h`.

### Documents library: `<DL>/`

Removed (spec R48): its parts are the toolkit's (above).

### Text Editor: `<TE>/`

Unchanged (spec R43). Its `file_dialog`, `alert_window`, `editor_state`
and `sys/` stay until a later run moves it onto the toolkit's layer.

### Spreadsheet: `<SP>/`

- **Job:** R2 to R12, R14's texts, R18 to R23's app side, R25 to R30,
  R32, R49, R53's choosers.
- **Depends on:** the toolkit's public API; Files' `browse/` entry headers,
  its sources compiled in (Build), in `file_chooser` and `main.cc` alone;
  `core/` on standard headers alone.
- **Interface:**
  - `core/` (pure): `sheet_memory.h` (`SheetMemory` port; `FallibleVector`,
    `FallibleText`); `address` (`Address`, `ParseAddress`, `AddressText`);
    `number_syntax` (`ParseNumber -> std::optional<double>`,
    `NumberDigits(double)` by `std::to_chars`, -0 as 0); `value` (`Value`:
    empty, number, text, `ErrorCode`); `formula_parser` (`Parse(input,
    memory) -> std::expected<Formula, ParseFailure>`, the grammar, 64
    deep); `formula` (`Formula`, a flat node array, and its references);
    `evaluator` (`Evaluate(formula, CellReader) -> Value`, Value rules);
    `dependency_index` (Approach); `sheet` (`Sheet`, 1,000 × 26 cells:
    `Commit(address, input) -> std::expected<Changed, NoMemory>`,
    `Clear`, `LoadAll(records)` with R11, `Input`, `ValueAt`, `ShownAt
    -> {text, ShownKind}` (R14: line breaks as spaces, cut to 256 bytes
    on a character boundary; `ShownKind` the core's `kStart`, `kEnd`,
    `kNumber`; built in a fixed buffer, allocating nothing), its range
    cells count (R3), `Prepare` and `Swap` giving a change that undoes
    itself, `LoadAll` moving the read texts in, not copying them); `csv` (`ReadCsv(bytes, memory) -> std::expected<Records,
    CsvFailure>`, `CsvFailure` `kTooBig` or `kNoMemory`, R28, R29;
    `WriteCsv(sheet, sink)`, R30); `edit_flow`
    (`EditFlow`: the app's view of the grid from its events, the pending
    edit's start, whether an edit is open or asked to open; what each
    event asks: an `OpenEdit` with the input, line breaks as spaces (R21),
    the committed text, R49's reopen; a settle's answer, Approach), acting
    on each event's own cell, never on `Selected()`;
    `sheet_session` (`SheetSession`, one per document, the
    app's session layer: owns its `Sheet` and `EditFlow`, prepares each
    commit and keeps it as a step through a `StepSink` (the document, whose
    undo stack holds it), swaps it in, and swaps a step's change back or
    again (`Reverse`);
    takes the grid's events, Settle and a later turn's post,
    and gives plain grid operations: set cells, select, open edit, end
    edit, refresh the address box and bar, settled, post; it keeps the
    cells whose `SetCell` gave `kNoMemory` and gives them again with its
    next sets (R49), and answers every settle and edit it asks for on
    every failure path).
  - Views: `sheet_window` (Document window: the address label, the bar,
    the `Column` of the `Grid` and the edit field, a thin adapter mapping the
    `Grid`'s events to `SheetSession` and its operations to `Grid` calls,
    `ShownKind` to `CellKind`, each `SetCell`'s result back to it, and
    keeping the edit field and the bar in step (R21));
    `sheet_document` (`SheetDocument`, the toolkit's `Document` for one
    sheet, owning its `SheetSession` and `sheet_window`: `Read` by `IsText`
    then `ReadCsv`, mapping `CsvFailure` to `Refusal`; `Show` loading and
    evaluating before the window's first transaction; `Write` by
    `WriteCsv`, owning or copying what it writes; `Settle` by
    `SheetSession`; `CanUndo`, `CanRedo`, `Undo`, `Redo` by `SheetSession`,
    so false while an edit is open or pending; `SetEdited` from `Saved` and
    `UndoChanged` on each `SessionOps::Changed`; `Refused` on its first
    transaction's `OnRefused`); `file_chooser` (`SheetFileChooser`, the
    toolkit's `FileChoosers` over Files' `Browser` and `FolderView`, as
    text-editor's Save and Open windows, until `org.solibre.file-chooser`);
    `run_spreadsheet` (`RunSpreadsheet(application, files, folders, home,
    icons, memory, say) -> int`: a `DocumentController` with
    `DocumentOptions` (`Spreadsheet`, Not text's and Too big's texts,
    `Untitled.csv`, `.csv`, the `Edit` menu), Messages' lines, `memory` the
    `SheetMemory` every sheet uses); `main.cc`, giving
    `SystemDocumentFiles()`, Files' folder source, the home and icons
    folders, and the heap's `SheetMemory`. No `edit_menu`: the toolkit's
    (Toolkit or app).
- **Entry points:** `main.cc`; tests use `core/*.h`, the view headers and
  `run_spreadsheet.h`.

### Bundle files and icons

- **Job:** R25's manifest and icon, R35, R36.
- **Interface:** `<SP>/manifest.kdl`, `<SP>/icons/spreadsheet.svg`;
  `config/kind-map.txt` gains Spreadsheet (built).

### Build: the Makefile

- **Job:** R36, R37.
- **Interface:** the toolkit's new `core/`, `sys/` and `api/` sources
  compiled into `libsolibre-toolkit` by its existing rules, `toolkit.map`
  unchanged; Spreadsheet built as Text Editor is (`TEXT_EDITOR_*`'s
  pattern): its objects plus Files' `browse/` objects from Files' work
  folder (`$(FILES_WORK)/browse/…`), its flags naming `<F>` and
  `<F>/browse`, linked to the toolkit and the C++ runtime through
  `library_ldflags` (ADR 0016), its stamp on the toolkit's digest;
  `CXX_ALSO_spreadsheet-render` gains `$(FILES_BROWSE_SOURCES)`; the
  icon rule; `STAGE_EDITION` stages Edition layout; test kinds
  `spreadsheet-core` (built), `spreadsheet-render`,
  `spreadsheet-grid-loop`; the toolkit's new tests in its existing
  `toolkit-core`, `toolkit-sys` and `toolkit-api` kinds; `update-references`
  runs the new render kinds and writes `sheet-boxes.txt` (the cells and bar
  the smoke test clicks). Text Editor's rules are unchanged.

### Smoke test: `scripts/smoke-desktop.sh`

- **Job:** R38, R47, Q4.
- **Interface:** writes `sums.csv` before boot 2's rows; each Smoke test
  row a step function after `editor quit`, polling its pass condition by
  one deadline per send, as desktop's design says. The first rebuild entry
  that adds a row times a full run first; past 7 minutes, the user is
  asked with the rows' seconds.

### Gates and tests

- **Job:** Testing, Boundary rules, R45, R46, Q1 to Q3, Q5, Q6.
- **Interface:** `scripts/check`: the new and widened rules; `CXX_FOLDERS`
  gains `<SP>` and its tests; where the duplication check (jscpd) finds
  the toolkit's document layer or `<SP>`'s `file_chooser` cloning Text
  Editor's code, the new side carries a `jscpd:ignore` naming the
  adoption run that removes Text Editor's copy (spec Assumptions; the
  user approved this on 2026-12-15), Text Editor staying untouched; `# No guide` for the manifests,
  SVG, PAM and CSV files. `scripts/audit`: version 7 seeds for `app`,
  `fuzz_manifest.cc`'s seeds gain `opens` lists, harnesses
  `fuzz_formula.cc` and `fuzz_csv.cc` (Q2), Mull subjects, and
  `sheet-speed` (Q3), a native program over Spreadsheet's core, the worker's
  grid modules and the toolkit's `GridCopy`.

## Boundary types

- **App to worker:** `set-cells` becomes the grid's `GridGroup` in
  `scene_tree`, checked on receipt (Approach), its texts taken into
  `GridCells` at commit; the grid
  calls are checked on receipt too, since a call applied at commit can no
  longer be refused as a protocol error; `GridEvent`s leave through
  `AppOutbox` as `grid-event`.
- **Worker to toolkit:** `grid-event` becomes `Cell`, `GridCommit` and
  texts in `core/dispatch`, which drops one whose cell is outside the
  grid's size; apps see no protocol type.
- **Sheet to grid:** a cell's `Value` becomes `{shown text, ShownKind}` in
  `Sheet::ShownAt`, a number as its shortest digits; `sheet_window` maps
  `ShownKind` to `CellKind`; the worker turns those into drawn text in
  `number_fit`.
- **Files:** bytes become `FileBytes` in the toolkit's `sys/`;
  `SheetDocument::Read` checks them with `IsText`, then `ReadCsv` makes
  `Records` of inputs, which `Sheet::LoadAll` classifies (R2), mapping
  `CsvFailure` to `Refusal`; `SheetDocument::Write` gives `WriteCsv`'s
  output as `TextChunks`, which `DocumentController` gives
  `DocumentFiles::Save`.
- **Toolkit to Files:** the document layer sees Save and Open windows
  only as `FileChoosers`; `file_chooser` turns Files' `Browser` choices
  into its answers.
- **Paths to formats:** a path becomes a `DocumentFormat` in
  `FormatOf`; a manifest's `opens` a `DocumentFormats` in `manifest`.

## Flows

- **Typing on a cell** (R19, R24, R34): `key` → `Interaction` →
  `GridEditor::Key` (pending text, drawn) → `grid-event` `pending` →
  `AppOutbox` → `Dispatch` → `Grid::OnPending` → `EditFlow` →
  `OpenEdit(the event's cell, edit field, "")` → `open-edit` → `GridEditor::OpenEdit` (the
  field holds the pending text, focused) → `opened`.
- **Committing** (R10, R19, R20): Enter → `GridEditor::EditKey` (commit
  with the field's text, move, grid focused, commit text drawn) →
  `committed`, then `selected` → `OnCommit` → `SheetSession`'s `EditFlow` (the event's cell; the text, after
  the input if `after_input`, cut at 1,024 bytes on a character
  boundary) → `DocumentSheet` → `Sheet::Commit` (staged
  recalculation, swapped in) → `SetCell` for each changed cell, the
  committed one always → `GridCopy` → one group of `set-cells` →
  `GridCells` at commit → `cells-set`; the commit text dropped.
- **A commit Spreadsheet can't hold** (R49): `Sheet::Commit` gives
  `NoMemory` → `SheetSession` gives a set of the cell's shown text and a
  post → `sheet_window` carries them out (`SetCell`, `Application::Post`)
  → after the turn's events, the post back to `SheetSession`, whose
  `EditFlow` decides: `Select` and `OpenEdit` with the commit's text, or
  nothing. A `SetCell` giving `kNoMemory` → `sheet_window` tells
  `SheetSession` → it keeps the cell and gives it again with its next
  sets.
- **Opening** (R11, R26, R28, R29, R31): Files → `open-document` →
  `FormatOf` → `Opener(csv)` → `open` → `DocumentController` →
  `DocumentFiles::Read` → a new `SheetDocument`'s `Read` (`IsText`,
  `ReadCsv`, staged) → `DocumentState::ReadDone` → `Show(title)` on
  `kShowDocument`, else the document destroyed and the alert shown as a
  `MessageDialog` → `Sheet::LoadAll` (every cell evaluated) → the window
  and every cell's `SetCell` in its first transaction → `cells-set`, or
  `cells-refused` or a `TakeGroup` giving `kNoMemory` → `OnRefused` →
  `Document::Refused` → No memory, the window closed; after the first
  transaction's answer, `sheet_window` ignores `OnRefused`, the toolkit
  resending (R49).
- **Saving** (R27, R30, R32, R53): Super+S → `DocumentController` →
  `DocumentState` → `kSettle` → `SheetDocument::Settle` (`EndEdit`, the
  commit) → `Settled(doc, true)` → `kWrite` (or `kShowSave` →
  `FileChooser::ShowSave` → its save answer → `SaveChosen`) →
  `SheetDocument::Write` (`WriteCsv`) → `DocumentFiles::Save` → `Saved`
  reset; `Settled(doc, false)` drops the Save.
- **Closing an edited document** (R27, R51): close button →
  `DocumentController` → `DocumentState::Close` → `kSettle`, then
  `kShowAlert` Save changes → `PromptDialog` owned by the window →
  `OnAnswered` → `Pressed` → close, save or keep.
- **Undo** (R23): Super+Z → the toolkit's `Edit` menu → the
  controller's focused document's `SheetDocument::Undo` → `SheetSession` →
  `DocumentSheet` (`SheetUndo`) → `Sheet::Commit` of the earlier input →
  `Select` (ignored if the user moved since) → `SetCell`s →
  `UndoChanged()` → the menu's enabling.
- **Scrolling** (R13, R17, R21, R24): `scroll` → `GridView`'s `Scroller`s
  → frame; the edit field follows from `EditFieldBox`, with no app.

## State and concurrency

- **Worker:** single-threaded. `SceneTrees` owns each grid's `GridCells`
  and pending group; `GridEditor` its selection, pending edit, commit
  texts, open edit and serials; `GridView` its offsets; `AppOutbox` the
  kept grid events and answers.
- **Core:** single-threaded; `FoundApp` holds each app's formats.
- **Toolkit:** the thread of `Run` owns each `GridCopy`, held by its
  `Grid`'s node state; `DocumentController` owns `DocumentState`, each
  `Document` and each `FileChooser`; the `Application` owns each dialog,
  as a window, the controller keeping a reference until it closes.
- **Spreadsheet:** single-threaded; each `SheetDocument` owns its
  `SheetSession`;
  reads and saves run on the loop's thread while the worker goes on
  editing (R24).

## Errors

- **Worker:** a broken `grid` rule, a second grid in a window, a grid
  message whose `node` isn't a grid, a bar or edit field that isn't a
  field of the window, a cell outside the grid, a cell's text that isn't
  UTF-8 or a `number` cell's that isn't a finite number in Number syntax
  is a protocol error, found on receipt; `number_fit` reads the exponent
  bounded, never by `std::stoi`; a group it can't keep on receipt or hold
  at the commit is `cells-refused`, no allocation of a group aborting the
  worker.
- **Core:** `invalid opens`; no opener is its Messages line, as now.
- **Toolkit:** `Error` values (`kOutOfRange`, `kTooLong`, `kTextInvalid`,
  `kNoMemory`, `kLimit`); `cells-refused` is `OnRefused(kNoMemory)`; a
  `TakeGroup` giving `kNoMemory` sends nothing and is
  `OnRefused(kNoMemory)` too, its cells going with the next group.
- **Toolkit's document layer:** `ReadFailure`, `Refusal` and `errno`
  become its alerts in `DocumentState`, shown as dialogs; a dialog's
  `Show` giving an error calls no handler, so the controller takes it at
  once as the alert's cancel button (every alert it shows has one), and a
  `FileChooser` the display refuses as its Escape, as text-editor R22's
  refused window; the dialogs' button rules are `kOutOfRange`.
- **Spreadsheet:** `ParseFailure` and a formula past the range cells are
  `#ERROR!`; `NoMemory` from the sheet is R49's path, or No memory on
  opening; `SetCell`'s `kNoMemory` is kept for the next sets (R49); `run_spreadsheet` prints
  Messages' lines.

## Dependencies

None new: `std::to_chars` and `std::strtod` are the C++ and C libraries'.
Guides: the brief's; KDL, SVG, PAM and CSV have none (Q6).

## Testing

- **Gate (native, sanitized, and again for coverage):**
  - `scene-rules`: the `grid` rules, `grid_geometry`.
  - `worker-core`: `GridCells` (whole groups, every failing allocation
    changing nothing), `number_fit` (R15's acceptance with a fake
    measure), `GridEditor` (R16, R19, R20, R22, R34: every key, press and
    count, the serial rules of `Select` and `OpenEdit`, `room` 0, and 1
    against a two-event move taking no effect),
    `GridView` (R13, R17, R21 against fake clocks), `interaction` and
    `focus` (first focus, R20's keys taken from fields), `app_outbox`
    (order, coalescing, the bound, answers), `scene_tree` (groups at
    commit, refused; every allocation failing in turn on receipt and at
    the commit, each answered `cells-refused` with nothing changed; a
    shrink of a full table; a set, a shrink past it and a growth in one
    transaction leaving no cell past the shrink), `GridEditor`'s
    `OpenEdit` ignored on another cell.
  - `worker-render`: `grid` (Reference cases).
  - `display-core`: `manifest` (`opens` lists), `FormatOf`, `app_model`,
    `app_sessions` (R31).
  - `toolkit-core`, `toolkit-api`: `GridCopy` and `Grid` against a fake
    worker (R33's errors, one group outstanding, an equal `SetCell` sent,
    a refusal's cells sent again with the next group, replay on a new session, `kLimit`, each
    event's cell and one outside the grid dropped, its serial still
    seen, every failing
    allocation in `Set` and `TakeGroup`, a failed take's cells in the
    next group, `Replay` then a take).
  - `toolkit-core`: `DocumentState` over text-editor R19 to R28's cases
    made generic, with `Refusal`, `kTooBig` and `kSettle` (Save, Save As,
    Close and a quit's walk waiting, going on and dropped, a quit held
    during a wait), untitled names, titles, the Save window's name and
    extension.
  - `toolkit-sys`: `SysDocumentFiles` against failing `FileCalls`
    (symlink, FIFO, the read limit, a short and a zero `write`, a failed
    rename leaving the old file, permission bits kept).
  - `toolkit-api`: the dialogs against the fake worker (buttons, Return
    on the default, Escape, the close button and Super+W with and without
    a cancel button, an answer closing the dialog first, the owner's close
    closing it unanswered, `kOutOfRange`); `DocumentController` with a
    fake `Document`, `DocumentFiles` and `FileChoosers` (each effect
    carried out, a document destroyed after a refused read, `Write`
    saved, settles answered either way, the `File` and `Edit` menus
    enabled by the focused document, `UndoChanged`, `Refused`).
  - Text Editor's tests: unchanged.
  - `spreadsheet-core`: every Value rule, error and grammar row (R2 to
    R9), the range cells limit (R3, an unchanged commit checked again),
    R10's acceptance order, R12's 26,000
    chain, cycles, CSV (R28 to R30, read after write byte for byte),
    `ShownAt` and `NumberDigits`, `EditFlow` and `SheetSession` (R18 to
    R23, R27, R49: events on cells other than the selection, an ignored
    `Select` then a commit, a failed `SetCell` given again, every settle
    answered), `SheetUndo`, `Saved`, each against a failing `SheetMemory`;
    `spreadsheet-render`: `sheet window`, the run's lines, R26 and R27
    over fakes of the toolkit's worker and `DocumentFiles`,
    `SheetDocument`'s undo calls while an edit is open, and
    `file_chooser`'s Save and Open windows on a fake folder (R32, R53).
  - `spreadsheet-grid-loop`: `GridEditor` and `SheetSession` run against
    each other through the test's own queue of grid events, with a
    `room` it sets, never `AppOutbox`, the app stopped or busy (R19's and
    R20's acceptance lines, R24, R49, a commit it can't hold then typing
    on the next cell before the post), the one test naming both
    components' internals (Boundary rules).
  - `desktop-render`: `desktop scale 2`.
  - bats: `edition_image.bats` (R36, links), `make_noop_build.bats` and
    `component_rebuilds.bats` (R37), `check_lines.bats` for the new rules.
- **Audit:** the harnesses (Q2), Mull and gcovr (Q1), `sheet-speed` (Q3),
  the smoke test (R47, Q4).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Documents |
| R2 | Spreadsheet (`sheet`, `number_syntax`) |
| R3 | Spreadsheet (`formula_parser`, `sheet`) |
| R4 | Spreadsheet (`formula_parser`, `address`) |
| R5 | Spreadsheet (`evaluator`, `value`) |
| R6 | Spreadsheet (`evaluator`) |
| R7 | Spreadsheet (`evaluator`) |
| R8 | Spreadsheet (`sheet`, `dependency_index`) |
| R9 | Spreadsheet (`evaluator`) |
| R10 | Spreadsheet (`sheet`, `dependency_index`) |
| R11 | Spreadsheet (`sheet`, `sheet_document`) |
| R12 | Spreadsheet (`sheet`) |
| R13 | Scene worker core (`grid_view`, `frame`, `scene_draw`), Scene rules (`grid_geometry`) |
| R14 | Spreadsheet (`sheet`), Scene worker core (`grid_view`, `number_fit`) |
| R15 | Scene worker core (`number_fit`), Spreadsheet (`number_syntax`) |
| R16 | Scene worker core (`grid_editor`, `interaction`), Drawing and themes |
| R17 | Scene worker core (`grid_view`) |
| R18 | Spreadsheet (`sheet_session`, `sheet_window`) |
| R19 | Scene worker core (`grid_editor`, `app_outbox`), Toolkit, Spreadsheet (`edit_flow`, `sheet_session`) |
| R20 | Scene worker core (`grid_editor`, `interaction`), Spreadsheet (`edit_flow`, `sheet_session`) |
| R21 | Scene worker core (`grid_view`, `interaction`, `frame`), Spreadsheet (`sheet_window`, `edit_flow`) |
| R22 | Scene worker core (`grid_editor`), Spreadsheet (`sheet_session`) |
| R23 | Spreadsheet (`sheet_document`, `sheet_session`), Toolkit (`document`: the `Edit` menu), Scene worker core (`grid_editor`) |
| R24 | Scene worker core (`grid_editor`, `grid_view`, `app_outbox`) |
| R25 | Spreadsheet, Bundle files and icons, Build |
| R26 | Toolkit (`document_state`, `document`, `document_files`), Spreadsheet (`sheet_document`, `run_spreadsheet`, `csv`) |
| R27 | Toolkit (`document_state`, `document`, `document_files`, `dialog`), Spreadsheet (`sheet_document`, `sheet_session`, `edit_flow`) |
| R28 | Spreadsheet (`csv`) |
| R29 | Spreadsheet (`csv`, `sheet_document`), Toolkit (`document_state`: `kTooBig`) |
| R30 | Spreadsheet (`csv`) |
| R31 | Display core (`manifest`, `document_format`, `app_model`, `app_sessions`) |
| R32 | Toolkit (`document_state`: the Save window's name and extension), Spreadsheet (`run_spreadsheet`, `file_chooser`) |
| R33 | Toolkit (`grid_copy`, `dispatch`), Scene worker core (`grid_cells`, `scene_tree`), Schemas |
| R34 | Scene worker core (`interaction`, `focus`, `grid_editor`), Toolkit, Schemas |
| R35 | Drawing and themes, Scene rules |
| R36 | Build, Bundle files and icons, Gates and tests |
| R37 | Build, Gates and tests |
| R38 | Smoke test, every component |
| R39 | Documents |
| R40 | Documents |
| R41 | Documents |
| R42 | Boundary rules |
| R43 | Text Editor (unchanged), Build (its rules unchanged) |
| R44 | Documents |
| R45 | Gates and tests |
| R46 | Gates and tests, Build |
| R47 | Smoke test |
| R48 | Removed (Documents library) |
| R49 | Spreadsheet (`sheet`, `edit_flow`, `sheet_session`), Toolkit (`grid_copy`: the resend, `dispatch`) |
| R50 | Documents |
| R51 | Toolkit (`dialog`, `looks`), Spreadsheet (through `DocumentController`) |
| R52 | Toolkit (`document_state`, `document`, `document_files`, `sys/document_files`), Boundary rules |
| R53 | Toolkit (`file_chooser.h`), Spreadsheet (`file_chooser`), Build |
| Q1 | Gates and tests |
| Q2 | Gates and tests |
| Q3 | Gates and tests (`sheet-speed`) |
| Q4 | Smoke test |
| Q5 | Boundary rules |
| Q6 | Gates and tests |

## Boundary rules

Each is a `check-lines.sh` rule run by `scripts/check` unless it says
otherwise; the earlier rules stand. Each new or widened rule is written,
and seen to fail on a planted breach, before the code it covers.

- **Scene rules are pure** (`scene-include`): `grid_geometry.h` names
  standard headers alone.
- **The display core names two scene headers** (`display-escape`):
  unchanged.
- **The toolkit's layers** (`toolkit-escape`): `core/` names
  `scene/grid_geometry.h` as it names `scene/`; `sys/` also names
  `<solibre/toolkit/document_files.h>`, the port `SysDocumentFiles`
  implements. No toolkit file names an app's header or Files' `browse/`:
  the rule's lists already refuse them, proven by a new breach,
  `toolkit-escape-browse`, an `api/` source naming
  `browse/core/files_ports.h`. `core/document_state` names standard
  headers and `types.h` alone, as `core/` does.
- **Public headers are self-contained** (`toolkit-public-include`): over
  `grid.h`, `dialog.h`, `document.h`, `document_files.h` and
  `file_chooser.h`, as over every toolkit public header.
- **Apps use only public APIs** (`app-include`): over `<SP>`.
  `<SP>/core/` names standard headers and its own; `<SP>`'s views also
  the toolkit's public headers and `core/`, and `file_chooser` alone also
  Files' `browse/` entry headers (`browse/core/browser.h`,
  `browse/core/listing.h`, `browse/core/files_ports.h`,
  `browse/folder_view.h`); `main.cc` the same, and
  `browse/sys/folders.h`; its tests anything its views may, with the
  shared test helpers. `<TE>`'s rules are as before this task.
  One named exemption: `<SP>/tests/grid-loop/` (kind
  `spreadsheet-grid-loop`) also names `<W>`'s `core/grid_editor.h` and
  `scene/grid_geometry.h`, and no other display header; no other `<SP>`
  file names a display header. The exemption goes once the toolkit's fake
  worker runs `GridEditor` itself, the loop test then moving to
  `spreadsheet-render` over that fake.
- **Each program speaks only its interfaces** (`program-protocol`):
  Spreadsheet names no `protocol/` header.
- **No Wayland or X11** (`no-foreign-display`): also over `<SP>`.
- **The worker opens no path** (R42, `worker-sandboxed`): its allow-list is
  unchanged.
- **Links** (audit, `edition_image.bats`, `check-bundles.sh`): `spreadsheet`
  and `text-editor` `NEEDED` only `libc.so`, `libc++.so.1` and the
  toolkit; `display-core` and the helpers gain none, the toolkit included.
- **The helpers stay small** (Q5): `helper sizes` at 2,000, unchanged.
- **No path literal:** the opengrep rule covers `<SP>`.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

**Built in batch 1 for `<DL>`, undone in the first commit after this
change** (spec R48; the user approved the removal on 2026-12-15), each
kept rule's breach still failing:
`check-lines.sh`'s `documents_allowed`, its `app_allowed` cases for
`<DL>` and the `<TE>` lines naming `<solibre/documents/…>`
(`editor_documents`, `documents` in `<TE>`'s `main.cc` and views, so
`<TE>`'s rules are as before batch 1), the `<DL>/include/` case of
`toolkit-public-include`, `<DL>/sys/` in `cxx-system-include`, and
`spreadsheet_allowed`'s `documents` (replaced by the browse headers
above); `check-bundles.sh`'s `org.solibre.documents` in `allowed_links`
and in the display check, and `export_problems` with `DOCUMENTS_MAP` and
`DOCUMENTS_EXPORTS`; `scripts/check`'s `DOCUMENTS_DIR` and its file
lists, and the `# No guide` lines for `documents.map` in `scripts/check`
and `scripts/audit`; the breaches `app-include-documents-core`,
`app-include-documents-outside`, `app-include-text-editor-documents-core`,
`bundle-links-documents-exports`, `cxx-system-include-documents-core`,
`no-foreign-display-documents`, `program-protocol-documents` and
`toolkit-public-include-documents` deleted; `bundle-links-text-editor`'s
`Rule:` line no longer naming the documents library; the held
`path-literal-documents.patch` dropped. New breaches:
`toolkit-escape-browse`, and one for `app-include` refusing a `browse/`
header in an `<SP>` view other than `file_chooser`.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-14 | Scene worker core, Flows | `GridView` draws an `after_input` commit as the shown text then its text; `EditFlow` cuts an `after_input` commit's text at 1,024 bytes | spec-reviewer 2 (spec-6): spec R19 now says both |
| 2026-12-14 | Scene worker core, Flows | `room` in `GridEditor`'s calls is the number of grid events the outbox can keep, not a bool: a move that ends a pending edit adds two (commit, selection) and takes no effect with one | spike: a bool can't tell a one-event key from a two-event one |
| 2026-12-14 | Scene worker core | `GridEditor::OpenEdit` opens in the formula bar when the pending edit was pressed there after the app asked for the edit field, whatever `field` it asked for | spike: the app's `OpenEdit` for typed text can be sent before it sees the bar press; its serial rules don't ignore it, so the bar press would be lost |
| 2026-12-14 | Spreadsheet | The evaluator is postfix over a stack of at most 600 values; a formula needing more is `#ERROR!`; `IF` is a jump pair, so only the branch taken is evaluated | spike: no recursion per operator or per cell, as R12 needs |
| 2026-12-14 | Spreadsheet | `SheetUndo` and `DocumentSheet` build a step aside (`Prepare`) before the sheet changes, then add it without failing; `Saved` keeps the file's inputs per cell | spike: R49 leaves undo steps and edited as they were |
| 2026-12-14 | Approach, Schemas, Scene worker core, Toolkit, Boundary types, Errors | `set-cells` carries its texts inline only (no `texts-memfd`); the toolkit ends a set at 256 cells or 8,192 bytes of text; the group is applied in place to the grid's one `GridCells`, never a copy of the grid's cells | spike: avoids a second memfd path; performance-reviewer 1, resource-leak-reviewer 7 (spike-1): the spike's copy-on-write map copied the whole grid per set |
| 2026-12-14 | Scene worker core | The open edit goes into the `field` node the app names: the frame moves and clips that node itself (before its text is laid out), so a field outside the cell area has an empty `visible` and takes no press | spike: proven by `test_window_scene_grid` |
| 2026-12-14 | Approach, Documents library, Toolkit | The spike's deviations go back to the design as lessons: `kSettle` stays in `DocumentState` (not `DocumentApp`'s `AfterSettling`), `GridCopy` stays fallible through `RopeAllocator` with `kNoMemory`, a window's grid count stays in the join counts (not a recount in `CheckJoin`), `FoundApp` keeps a `DocumentFormats` set (not a bool per format), and the documents library is a shared object (R36) | architecture-reviewer 2, 3, 12, 13, resource-leak-reviewer 2 (spike-1): one owner of each state, and R49 holding across components |
| 2026-12-14 | Approach (Commit first), Testing | While an action waits on a settle, a Save, Save As or Close of that document is ignored and a Quit is held until the wait ends; every action `EditFlow` asks is answered on every failure path | architecture-reviewer 2, resource-leak-reviewer 3 (spike-1): a quit asked during a wait was lost, and a wait could outlive a failed allocation |
| 2026-12-14 | Approach, Spreadsheet, Flows, State, Testing, Traceability | `SheetSession`, a pure core piece in `core/`, owns a document's `DocumentSheet` and `EditFlow` and gives plain grid operations; `sheet_window` is a thin adapter; the heap's `SheetMemory` comes from `main.cc` through `RunSpreadsheet` | architecture-reviewer 1, 9 (spike-1): the window held the session's work, untestable without a display, and the memory a singleton |
| 2026-12-14 | Build, Testing, Boundary rules | `spreadsheet-grid-loop` runs `GridEditor` against `SheetSession`, the one named exemption from `app-include` | architecture-reviewer 5 (spike-1): the loop test reached the worker's internals from Spreadsheet's core tests |
| 2026-12-14 | Documents library, Build | `DocumentContent` tells `DocumentApp` back only through `DocumentEvents`; no public header beyond those listed; `files_ports.h` the named exception; the first build entry proves the shared object and its exports from outside | architecture-reviewer 6, 7, 8 (spike-1) |
| 2026-12-14 | Approach, Scene worker core, Toolkit, Errors | Each grid event names its cell and the app acts on it; the toolkit drops an event outside the grid's size | bug-reviewer 1, security-reviewer 6 (spike-1); spec Toolkit API |
| 2026-12-14 | Approach, Scene rules, Scene worker core, Boundary types, Errors | The worker checks every grid message on receipt: number cells finite in Number syntax, each cell's text UTF-8, `bar` and `field` fields of the window, one grid per window, `node` a grid; each grid call is one pending change; `number_fit` never uses `std::stoi` | bug-reviewer 2, 9, security-reviewer 1, 2, 4 (spike-1): one app's cell could abort the worker |
| 2026-12-14 | Approach, Spreadsheet | `ShownAt` builds in a fixed buffer, allocating nothing; `Saved` keeps only changed cells' earlier inputs, `LoadAll` moving read texts in | resource-leak-reviewer 1, 5 (spike-1) |
| 2026-12-14 | Approach, Spreadsheet, Errors | `Sheet` counts its range cells (spec R3); `SheetSession` gives a `SetCell` that failed again with its next sets (spec R49); `edit_menu` enables Undo and Redo only with no edit open or pending | spec R3, R49 and R23 (spike-1 review) |
| 2026-12-14 | Display core | `document_format.h` `FormatOf(path)`, `AppModel::Opener(format)` | spike: R31 routing, tested |
| 2026-12-14 | Scene worker core, Testing | The body now matches the `room` row: `room` a count, `app_outbox` gives `GridRoom()` (not `HasGridRoom()`), more events than `room` take no effect, tested with one left against a two-event move | architecture-reviewer 1 (design-4) |
| 2026-12-14 | Approach | The parser recurses through brackets and calls; the evaluator runs the postfix form over a bounded stack, as the evaluator row says | architecture-reviewer 2 (design-4) |
| 2026-12-14 | Toolkit, Errors, Testing | `TakeGroup` gives `std::expected`, `kNoMemory` keeping its cells for the next group (spec R49); `Replay` marks every cell changed by a flag, allocating nothing | architecture-reviewer 3 (design-4) |
| 2026-12-14 | Flows | R49's flow goes through `SheetSession`, with the `kNoMemory` resend | architecture-reviewer 4 (design-4) |
| 2026-12-14 | Testing, Boundary rules | The grid-loop test uses its own event queue, never `AppOutbox`; the exemption names its two headers alone and how it ends | architecture-reviewer 5 (design-4) |
| 2026-12-14 | Approach, Scene worker core | A formula past the range cells references no cell (spec R3); the hidden edit field takes no traversal focus (spec Tree rules) | spec-reviewer 1, project-docs-reviewer 1 (spec-8) |
| 2026-12-14 | Kind of software, Spreadsheet, Change log | "application" outside the `Application` class replaced | project-docs-reviewer 2 (spec-8): the glossary keeps the word to the class |
| 2026-12-14 | Toolkit, Flows, Errors | A `TakeGroup` giving `kNoMemory` calls `OnRefused(kNoMemory)`; on a window's first transaction it is No memory, after it `sheet_window` ignores `OnRefused` | spec R26, R33, R49 (spec-reviewer 1, spec-9) |
| 2026-12-14 | Approach, Scene worker core, Boundary types, Errors, Testing | A transaction's pending cell sets are kept in a `GridGroup` through the grid's `RopeAllocator` as they arrive, a failure marking the group refused; `GridCells::Apply` takes its texts, allocating only the table's growth; `SceneTrees` makes each grid's `GridCells` and `GridGroup` with its own allocator when it creates the node (no late `UseAllocator`) | spec-reviewer 1, architecture-reviewer 1, 5, bug-reviewer 3 (spike-2), spike Finding C: the spike's `std::vector`/`std::string` group aborted the worker on a failed allocation |
| 2026-12-14 | Approach, Scene worker core, Testing | A shrinking `set-grid` drops the group's cells past it on receipt; at the commit the table is cut first to the transaction's smallest size, at the table's cost, allocating nothing | architecture-reviewer 6, bug-reviewer 4 (spike-2): the cost claim was wrong for a shrink, and a shrink then growth kept cells past the shrink |
| 2026-12-14 | Documents library, Build, Boundary rules | `export.h` (`SOLIBRE_DOCUMENTS_EXPORT`) is a public header and every public class with out-of-line members and public free function is marked; `AppTexts` stays in `document_app.h`; `browse/` compiled by the library's own PIC, hidden rule with Files' flags from one `FILES_BROWSE_CXXFLAGS`; the ports-from-outside test built with an app's flags by the gate; the library's exports checked where the toolkit's are | spec-reviewer 2, architecture-reviewer 2, 3, 4 (spike-2), spike Findings A and B: an unmarked `IsText` was hidden and Text Editor failed to link |
| 2026-12-14 | Approach, Schemas, Scene worker core, Toolkit, Testing | `open-edit` names its cell, ignored when the selection isn't it; `dispatch` records a dropped event's serial as seen | spec R49, Toolkit API (bug-reviewer 1, 5, spike-2) |
| 2026-12-14 | Approach, Testing | `Sheet::Commit` checks an unchanged commit of a formula past the range cells again | spec R3 (bug-reviewer 2, spec-reviewer 3, spike-2) |
| 2026-12-15 | Boundary rules | `app-include` lets `<SP>/tests/` and `<SP>/tests/grid-loop/` include the shared test helpers `tests/support/check.h` and `tests/support/cxx/expect.h`, as every other bundle's tests do | batch 3 gate: the rule's list left them out |
| 2026-12-15 | Kind of software, Approach, Toolkit or app, Toolkit, Documents library, Text Editor, Spreadsheet, Bundle files and icons, Build, Gates and tests, Boundary types, Flows, State, Errors, Testing, Traceability, Boundary rules | `org.solibre.documents` dropped: its manifest, `export.h`, `documents.map`, shared object, kinds and gate rules go, and batch 1's `<DL>` rules and breaches are undone as Boundary rules lists; Text Editor is unchanged | user decision (2026-12-15), spec R43, R48; ADR 0021 |
| 2026-12-15 | Approach, Toolkit, Errors, Testing, Traceability | The toolkit gains `dialog.h`, `document.h`, `document_files.h`, `file_chooser.h`, `core/document_state`, `sys/document_files` and `api/` sources for them; `types.h` gains `FileId`, `ReadFailure`, `Refusal`; `toolkit-escape` lets `sys/` name `document_files.h` | spec R51 to R53; ADR 0022 |
| 2026-12-15 | Approach, Spreadsheet, Flows, Build, Boundary rules | `SheetDocument` (the toolkit's `Document`) replaces `sheet_content`; `edit_menu` goes, the toolkit's `Edit` menu acting through `Document`'s undo calls; `file_chooser` fills `FileChoosers` over Files' `browse/`, compiled in as Text Editor's; `app-include` lets only `file_chooser` and `main.cc` name `browse/` | spec R23, R53; the toolkit can't depend on Files |
| 2026-12-15 | Approach | `SheetUndo` stays the app's; the toolkit gains no undo stack | ADR 0022: a stack outside `SheetMemory` breaks ADR 0020, and R27's edited isn't a clean mark |
| 2026-12-15 | Approach | Toolkit or app table: where each new widget and behavior goes, with the AppKit, Windows, Qt and SerenityOS precedent | user rule (2026-12-15), ADR 0021; research/stock-widgets.md |
| 2026-12-15 | Toolkit, Flows, Errors | A dialog is held with its window's node and tied to its owner by an internal close observer on the owner's `WindowNode`, never `Window::OnClose`; `DocId` and the focused document leave the public `document.h`; the clipboard run adds a handle to the `Edit` menu; a dialog `Show` that fails calls no handler, so the controller takes it as the alert's cancel button | architecture-reviewer 1, 3, 4 (design-7); spec-reviewer 1 (spec-11) |
| 2026-12-15 | Kind of software | `<DL>` kept in the abbreviations as the dropped library's path, for the batch-1 undo list | architecture-reviewer 5 (design-7) |
| 2026-12-15 | Gates and tests, Boundary rules | The batch-1 undo (the held `path-literal-documents.patch` included, Text Editor's app-include rules restored) and the `jscpd:ignore` comments are settled | user approval (2026-12-15) |
| 2026-12-15 | Interface (`sheet_window`) | The window holds a stretching `Column`, not a `Box`, below the bar (the spec's Document window) | batch 5 build: a `Box` couldn't size the grid |
| 2026-12-15 | Approach, Scene protocol | `app.kdl` is version 7 and `worker.kdl` stays at version 6, as the files-app task took version 6 and message ids 61 to 64 first: the grid's messages are ids 65 to 72; the decision records are 0018 to 0022 | rebase on master (files-app) |
| 2026-12-16 | Approach (Memory a sheet can't hold) | Now: toolkit-parts R58, R54: the port, containers and optional `Allocate` are the toolkit's `memory.h`; `Commit` and `Clear` are `Prepare` and `Swap` | toolkit-parts batch 1 |
| 2026-12-17 | Approach, Traceability | Now: toolkit-parts R54: `sheet_undo`, `saved` and `document_sheet` go; `sheet_session` keeps each change as a step on its document's stack (a `StepSink` the document is), Edited being the stack's clean mark | toolkit-parts build batch 4 |
| 2026-12-22 | Save and Open windows | `Now: file-libraries R8, R9`: the windows are the file-chooser library's `FolderChooser`; Files' `browse/` is gone. | file-libraries build batch 4 |
| 2026-12-29 | Scene protocol (`select-cell`, `open-edit`) | `Now: file-tracking R39` on both rows: `seen` is gone from the wire | rebuild-1 project-docs-reviewer 4 |
| 2026-12-28 | Scene protocol, Flows | A `Now: file-tracking R46` line: the `grid-event` message and its `grid-event-kind` enum are gone (file-tracking step I2c); the toolkit's grid input makes the events, so the rows and flows naming them are historical | file-tracking J (build batch 7a) |
