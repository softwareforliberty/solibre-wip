# Design: spreadsheet

## Kind of software

Kinds and conventions as in text-editor's and system-settings' designs,
which this design extends:

- **OS components** (the OS components guide): the scene worker and the
  display core stay pure cores with thin edges and one single-threaded loop
  each.
- **System libraries** (the Libraries guide): the toolkit's `Grid`, and the
  new private library `org.solibre.documents`, each behind public headers
  and an export list.
- **Spreadsheet,** under the Desktop applications guide at the scale of a
  small application, as Text Editor: a pure core (the sheet, formulas,
  CSV) with ports, views that wire widgets to it, no `sys/` of its own
  (the documents library's edge reads and writes files), and `main.cc`.
- **Build tooling and tests:** the Makefile, protogen's schemas, the gates,
  the audit's harnesses and measurement, and the smoke test.

`<D>` is `src/services/org.solibre.display`; `<C>` and `<W>` are its
`display-core/` and `display-worker/`; `<K>` is
`src/libraries/org.solibre.toolkit`; `<DL>` is
`src/libraries/org.solibre.documents`; `<F>` is
`src/applications/org.solibre.files`; `<TE>` is
`src/applications/org.solibre.text-editor`; `<SP>` is
`src/applications/org.solibre.spreadsheet`.

## Approach

**The sheet is the app's; the grid shows texts**
([0017](../../adr/0017-a-grid-shows-texts-the-sheet-is-the-apps.md)).
Spreadsheet's pure core holds every cell's input, parsed formula, value and
dependencies; `Grid` and the worker hold only each cell's shown text and
kind (R25, R33). A recalculation gives the cells whose shown text changed,
and the sheet window sets just those. This answers the brief's first
question: no model type enters the toolkit now; a shared model layer can
later sit above `Grid` and feed `SetCell`.

**The worker fits numbers**
([0018](../../adr/0018-the-scene-worker-fits-a-number-to-its-cell.md)).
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
recurses per cell (R12); the parser and evaluator recurse only through
brackets and calls, at most 64 deep (R3), and read operator chains and
unary minus in loops.

**Memory a sheet can't hold**
([0019](../../adr/0019-a-sheet-allocates-through-a-port-and-stages-each-change.md)).
Every allocation of a sheet goes through a `SheetMemory` port, into the
core's own small containers, never a `std::` container, which would abort
on failure under `-fno-exceptions`. A change builds its new cell data and
every recalculated value aside, then swaps them in, so a failure at any
step changes nothing (R49). The worker's `GridCells` and the toolkit's
`GridCopy` hold cell texts the same way, through `scene::RopeAllocator`.

**The grid in the worker.** Each `grid` node has a `GridEditor` (the
selection, the pending edit, commit texts drawn until the app sets their
cells, the open edit and the event serials) and a `GridView` (two
`Scroller`s, one per axis, the shown cells, the edit field's place). Keys
and presses reach the editor through `Interaction`; it answers with
`GridEvent`s for the app, focus changes and reveals. The worker ends an
open edit itself on R20's keys and presses. Each event takes the grid's
next serial; the app's `select-cell` and `open-edit` carry the serial it
has seen, and the worker ignores them as the Toolkit API says, by keeping
the serial of the latest move, edit start, pending change and drop. The
open edit's field is an ordinary `field` node the app keeps after the grid;
the worker draws it, and lets it take presses, only while an edit is open
in it, at its box moved by the grid's scroll and clipped to the grid's cell
area (R21).

**Cell sets.** The toolkit sends one turn's changed cells of a grid as one
group of `set-cells`, at most 256 cells each, in that turn's transaction,
and keeps one group outstanding per grid, the next waiting until
`cells-set` or `cells-refused` answers it, as text areas keep one set
(text-editor's design). The worker holds a group whole or not at all,
reserving it first at the commit. A set's texts go inline up to 8,192
bytes, else in a sealed memfd, as `area-edited`'s do.

**Documents shared.** Text Editor's document pieces move into
`org.solibre.documents` (R48): `DocumentState`, the generic state that was
`EditorState`, with its effects; `DocumentApp`, which carries them out as
`EditorMain` did, over a `DocumentContent` port each app implements (read
bytes into content, show, write, settle an open edit); the Save and Open
windows over Files' `browse/`, compiled into the library; the alerts; the
File menu; and the safe reading and saving edge. Text Editor keeps its
text decoding and its document window.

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
- **`worker.kdl` stays at version 5.** The core keeps each found app's
  formats and routes `open-document` itself; nothing in the worker reads
  them, so `worker` carries none and isn't bumped. Not chosen: a format
  on `open`, which no app reads; a version 6 with no change behind it.
- **The sheet's undo is its own.** `SheetUndo` keeps a cell's inputs
  before and after; the worker's `UndoHistory` is about carets and merged
  typing inside one text, and an app can't link the display's code. Not
  chosen: moving `UndoHistory` into a library for a different job.
- **Commit first.** `DocumentState` holds the Save, Save As, close or
  quit waiting on a commit: it gives `kSettle` for the document, a quit's
  walk for each document before reaching it, and goes on at
  `Settled(doc, true)` or drops the action at `Settled(doc, false)`
  (R27). `DocumentApp` carries out `kSettle` by
  `DocumentContent::Settle(doc)`, which always answers once, from the
  loop, never inside the call: Spreadsheet's `EditFlow` answers true at
  once with no edit open, or once it knows an asked `OpenEdit` was
  ignored (a move or drop it hadn't seen when asking arrives before any
  `opened`), else after `EndEdit` at the commit or cancel; a commit it
  can't hold answers false (R49). Not chosen: writing the sheet without
  the open edit; the wait in `DocumentApp`.

## Components

### Documents

- **Job:** R1 (the first commit), R39, R40, R41, R44.
- **Interface:** gui.md (R1); the README; `<SP>/docs/`, `<DL>/docs/` and
  its `Doxyfile`; the toolkit's, display's, Files' and Text Editor's pages;
  `docs/README.md`; each `Now: spreadsheet R<n>` line and change log row of
  R44, in the commit of the part each describes; `docs/README.md`'s list
  of decision records gains 0017, 0018 and 0019; the README's layout
  section names `<SP>` and `<DL>` with their `docs/` (R39). Besides R44's
  list, the design adds: scene-workers R6 (the outbox keeps grid events,
  Approach); toolkit-demo R54 (a new session sends every cell again), R34
  and its Limits row of kept messages (grid events kept, at most 4,096,
  and the newest `cells-set` or `cells-refused` of each grid); desktop R5
  (`opens` a list, R31) and its Edition layout (Spreadsheet's entries,
  its tile the dock's second, System Settings' now third); text-editor's
  design (a change log row: its Text Editor component's pieces moved to
  `<DL>`; Files' Entry points now also for `<DL>`'s code and `<SP>`'s
  tests; `app-include`'s `browse/` rule now `<DL>`'s, compiled into the
  library; Links: `text-editor` also `NEEDED` `libsolibre-documents.so.0`);
  and desktop's design change log (`app-include` over `<SP>` and `<DL>`).

### Schemas: `<D>/protocol/`

- **Job:** the App interface's wire.
- **Interface:** `app.kdl` version 6: `node-kind` gains `grid` 10; enum
  `cell-kind` (`start`, `end`, `number`); enum `grid-event-kind`
  (`selected`, `start-edit`, `pending`, `dropped`, `opened`, `committed`,
  `cancelled`, `cleared`); struct `grid-cell` (`row` max 999,999, `column`
  max 1,023, `kind`, `bytes` max 256). `worker.kdl` unchanged, version 5
  (Approach).

  | Message | From | Fields |
  | --- | --- | --- |
  | `set-grid` | app | `item`, `container`, `rows` 1 to 1,000,000, `columns` 1 to 1,024, `enabled`, `bar` (a `field` node, or -1) |
  | `set-cells` | app | `cells` (list of `grid-cell`, max 256), `texts` (max 8,192), `texts-memfd` (optional, max 65,536) |
  | `select-cell` | app | `row`, `column`, `seen` |
  | `open-edit` | app | `field`, `text` (max 1,024), `seen` |
  | `end-edit` | app | none |
  | `grid-event` | worker | `serial`, `kind`, `row`, `column`, `in-bar`, `after-input`, `text` (max 1,024) |
  | `cells-set`, `cells-refused` | worker | none |

  Each also has `window` and `node`.

### Scene rules: `<D>/scene/`

- **Job:** the `grid` tree rules, role and limits; the grid's geometry.
- **Interface:** `rules.h`: a `grid`'s parent rules are a field's; one per
  window; its `bar` and an `open-edit`'s `field` are `field` nodes of its
  window, else a protocol error. Roles gain `grid`. `limits.h`: Limits'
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
  - `grid_cells` (new, pure): `GridCells`, the shown text and kind of each
    set cell, sparse, through a `RopeAllocator`: `Apply(group) -> bool`,
    whole or nothing; `Resize(rows, columns)`, dropping cells past it;
    `At(cell)`.
  - `number_fit` (new, pure): `FitNumber(digits, width, measure) ->
    std::string`, R15 over the shortest digits; `measure` gives a text's
    width in `font.body`.
  - `grid_editor` (new, pure): `GridEditor`: `Key(GridKey, text, room)`,
    `Press(CellAt result, count, room)`, `BarPressed(room)`,
    `EditKey(GridKey, room)` (R20's keys on the open edit's focused field,
    with its text), `FieldPressed(field, room)`, `Select(cell, seen)`,
    `OpenEdit(field, text, seen) -> std::optional<OpenedEdit>`,
    `EndEdit(text)`, `CellsSet(cells)` (dropping their commit texts),
    `Resize`; `room` is whether `AppOutbox` can keep another grid event,
    which `window_scene` asks before each call, a key or press that would
    add an event taking no effect without it; each giving `GridEffects`: `GridEvent`s, a focus change, a
    reveal. `Selected()`, `Pending()`, `CommitText(cell)`, `OpenField()`.
  - `grid_view` (new, pure): `GridView`, one per grid: its `Scroller`s for
    x (a scroll's `dx`) and y; `CellArea(box)`; `Reveal(cell)` (R17);
    `Shown(box, now) -> GridShown`, the shown rows, columns, headers,
    texts (pending and commit texts over the cells' own, an `after_input`
    commit's as the shown text then its text (R19), numbers through
    `FitNumber`), selection and bars; `EditFieldBox(field box, now)`, moved
    and clipped (R21).
  - `scene_tree`: the `grid` kind and its `GridProps` (`container`, rows,
    columns, enabled, bar); `set-grid`; `set-cells` kept with the pending
    tree and applied at commit as one group per grid into the grid's
    `GridCells`, which `SceneTrees` alone owns; the group's answer.
  - `interaction`: a grid is a control and a scroll target; a press on it
    focuses it and goes to `GridEditor`; a focused grid's keys (R34) and
    the open edit's fields' R20 keys go to it, never as `key`, traversal or
    `submitted`; a press on the bar with no edit open is `BarPressed`; the
    arrow over a grid; the hidden edit field takes no press.
  - `focus`: a window's first focus is its first grid (R34).
  - `layout`, `frame`, `scene_draw`: a grid's box as a box's; its cells
    from `GridView::Shown`; the edit field at `EditFieldBox`.
  - `window_scene`: owns each grid's `GridEditor` and `GridView`, applies
    `GridEffects`, drops them with the node; `TakeGridEvents()`.
  - `app_outbox`: grid events kept in the one queue in order, coalesced and
    bounded (Approach), `HasGridRoom()`; the newest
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

- **Job:** R33, R34's app side, R49's toolkit side.
- **Depends on:** as now; `core/` on `scene/grid_geometry.h`.
- **Interface:**
  - Public: `grid.h` (new): `Grid(Application &)` as the Toolkit API, with
    `CellKind` and `GridCommit` (Approach); `error.h` gains `kTooLong` (a
    shown text over 256 bytes) and `kLimit` (a second grid in a window),
    as the spec names them; `types.h` gains `Cell {row, column}`;
    `toolkit.h` includes `grid.h`.
  - `core/grid_copy` (new, pure): `GridCopy`, one per grid: the cells as
    the app set them, through a `RopeAllocator`; the changed cells since
    the last group; the outstanding group's cells;
    `Set(cell, text, kind) -> std::expected<void, Error>`, every call
    marking its cell changed, an equal text and kind included (R19's
    drawn commit text is dropped only by a set);
    `TakeGroup(memory) -> std::optional<CellGroup>`, at most 256 cells a
    set, texts over 8,192 bytes sealed through `TextMemory`;
    `Answered(refused)`, a refusal marking the group's cells changed again,
    so the next group carries them as the app last set them (R33, R49);
    `Replay()`, every cell as one group (R33's new session).
  - `core/node_state`, `core/dispatch`: a grid's last serial seen, its
    selection and its window's grid count; `grid-event`, `cells-set` and
    `cells-refused` to the grid's handlers, in order.
  - `core/looks`: the `Grid` default look; the role `grid`.
- **Entry points:** as now, and `grid.h`.

### Documents library: `<DL>/`

- **Job:** R48; R26, R27 and R32's document flow for both apps; R43 with
  Text Editor.
- **Depends on:** the toolkit's public API; Files' `browse/` (compiled into
  the library); `sys/` on libc and `<solibre/paths.h>`.
- **Interface:**
  - Public, `include/solibre/documents/`: `document_files.h` (`FileId`,
    `ReadFailure`, `FileBytes`, `TextChunks`, the `DocumentFiles` port,
    `IsText(bytes)`: valid UTF-8 and no NUL); `document_state.h`
    (`DocumentState`, `EditorState` made generic: `ReadDone` takes
    `std::variant<FileId, ReadFailure, Refusal>`, `Refusal` one of
    `kNotText`, `kTooBig`, `kNoMemory`; `AlertKind` gains `kTooBig`;
    `ContentRefused(doc)` for `TextRefused`; effect `kSettle` and event
    `Settled(doc, bool)`, holding the action waiting on a commit,
    Approach); `document_app.h`
    (`DocumentApp(application, ports, DocumentContent &, AppTexts)`, where
    `AppTexts` holds the alert title, Not text's text, the untitled name
    and the extension a dot-less saved name gains, none for Text Editor;
    `Edited(doc, bool)`, `Focused(doc)`, `FocusedDocument() ->
    std::optional<DocId>` (read from `DocumentState`), `CloseAsked(doc)`,
    `Gone(doc)`, `Refused(doc)`, `Settled(doc, bool)`, `Start(opening)`,
    which adds the File menu, the app adding its own after it);
    `content.h` (`DocumentContent`: `Take(FileBytes) ->
    std::expected<void, Refusal>`, staging one read, which `DocumentApp`
    hands on by `Show(DocId, title) -> Shown` when `ReadDone` gives
    `kShowDocument`, else frees by `Drop()`; `Raise`, `Close`, `Retitle`,
    `Chunks(DocId) -> TextChunks` (line endings or CSV inside, the save
    itself by `DocumentApp` through `DocumentFiles::Save`), `Settle(DocId)`,
    answered by `Settled` (Approach)); `system.h`
    (`SystemPorts()`: the files, Files' folders, the home folder and
    Files' icons folder, for `main.cc`).
  - `core/` (pure, moved from `<TE>/core/`): `document_state`, `titles`,
    `save_name` (with `AppTexts`' names), `text_check`.
  - `sys/` (moved): `document_files` (`SysDocumentFiles`), `descriptor.h`,
    `file_calls.h`.
  - Views (moved): `file_dialog`, `alert_window`, `file_menu`,
    `document_app`.
  - `manifest.kdl`: `library visibility="private"
    linkers="org.solibre.text-editor org.solibre.spreadsheet"`;
    `documents.map` exports `solibre::documents` alone.
- **Entry points:** the public headers; its tests also `core/*.h`,
  `sys/*.h` and the view headers.

### Text Editor: `<TE>/`

- **Job:** R43.
- **Depends on:** the toolkit's and `org.solibre.documents`' public APIs.
- **Interface:** `core/document_text` as now, its UTF-8 check through
  `IsText`; `text_content` (new): `TextContent`, its `DocumentContent`:
  each document's window and line ending; `document_window`,
  `document_model` as now; `run_text_editor` over `DocumentApp`;
  `main.cc` gives `SystemPorts()`. `editor_state`, `titles`, `save_name`,
  `editor_main`, `editor_menu`, `file_dialog`, `alert_window` and `sys/`
  go to `<DL>`, with their tests.
- **Entry points:** `main.cc`; tests use `core/*.h`, the view headers and
  `run_text_editor.h`.

### Spreadsheet: `<SP>/`

- **Job:** R2 to R12, R14's texts, R18 to R23's app side, R25 to R30,
  R32, R49.
- **Depends on:** the toolkit's and `org.solibre.documents`' public APIs;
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
    `kNumber`)); `sheet_undo` (`SheetUndo`, 100 steps); `saved`
    (edited by a count of cells differing from the inputs last read or
    saved, R27); `csv` (`ReadCsv(bytes, memory) -> std::expected<Records,
    CsvFailure>`, `CsvFailure` `kTooBig` or `kNoMemory`, R28, R29;
    `WriteCsv(sheet, sink)`, R30); `edit_flow`
    (`EditFlow`: the app's view of the grid from its events, the pending
    edit's start, whether an edit is open or asked to open; what each
    event asks: an `OpenEdit` with the input, line breaks as spaces (R21),
    the committed text, R49's reopen; a settle's answer, Approach);
    `document_sheet` (`DocumentSheet`:
    a `Sheet`, its `SheetUndo` and `Saved`, each change giving the cells
    to set and edited).
  - Views: `sheet_window` (Document window: the address label, the bar,
    the `Box`, the `Grid` and the edit field, wired to `EditFlow` and
    `DocumentSheet`, mapping `ShownKind` to `CellKind`; R49 through
    `Application::Post`); `edit_menu` (Edit menu, R23, over
    `DocumentApp::FocusedDocument()`); `sheet_content` (`SheetContent`,
    its `DocumentContent`: `Take` by `IsText` then `ReadCsv`, mapping
    `CsvFailure` to `Refusal`, `Show` loading and evaluating before the
    window's first transaction, `Chunks` by `WriteCsv`, `Settle` by
    `EditFlow` and `EndEdit`); `run_spreadsheet` (`RunSpreadsheet(application, ports,
    say) -> int`, Messages' lines); `main.cc`.
- **Entry points:** `main.cc`; tests use `core/*.h`, the view headers and
  `run_spreadsheet.h`.

### Bundle files and icons

- **Job:** R25's manifest and icon, R35, R36.
- **Interface:** `<SP>/manifest.kdl`, `<SP>/icons/spreadsheet.svg`;
  `<DL>/manifest.kdl`; `config/kind-map.txt` gains both bundles.

### Build: the Makefile

- **Job:** R36, R37.
- **Interface:** `org.solibre.documents` built as the toolkit is: its
  objects and Files' `browse/` sources compiled PIC into
  `libsolibre-documents.so.0` by `documents.map`, its stamp on its sources'
  and the toolkit library's digests; Text Editor and Spreadsheet linked to
  both libraries' bundle folders, their stamps on both digests; Text
  Editor links no `browse/` objects; the icon rule; `STAGE_EDITION` stages
  Edition layout; test kinds `documents-core`, `documents-sys`,
  `documents-render`, `spreadsheet-core`, `spreadsheet-render`, the moved
  tests out of `text-editor-*`; `update-references` runs the new render
  kinds and writes `sheet-boxes.txt` (the cells and bar the smoke test
  clicks).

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
  gains `<SP>`, `<DL>` and their tests; `# No guide` for the manifests,
  SVG, PAM and CSV files. `scripts/audit`: version 6 seeds for `app`,
  `fuzz_manifest.cc`'s seeds gain `opens` lists, harnesses
  `fuzz_formula.cc` and `fuzz_csv.cc` (Q2), Mull subjects, and
  `sheet-speed` (Q3), a native program over Spreadsheet's core, the worker's
  grid modules and the toolkit's `GridCopy`.

## Boundary types

- **App to worker:** `set-cells` becomes a group in `scene_tree`, its memfd
  mapped by `WorkerOutput::MapAreaText` in `sys/output.cc` and checked
  with `IsText`, then copied into `GridCells` at commit; `GridEvent`s leave through `AppOutbox` as
  `grid-event`.
- **Worker to toolkit:** `grid-event` becomes `Cell`, `GridCommit` and
  texts in `core/dispatch`; apps see no protocol type.
- **Sheet to grid:** a cell's `Value` becomes `{shown text, ShownKind}` in
  `Sheet::ShownAt`, a number as its shortest digits; `sheet_window` maps
  `ShownKind` to `CellKind`; the worker turns those into drawn text in
  `number_fit`.
- **Files:** bytes become `FileBytes` in `<DL>/sys`; Spreadsheet checks
  them with `IsText`, then `ReadCsv` makes `Records` of inputs, which
  `Sheet::LoadAll` classifies (R2), `sheet_content` mapping `CsvFailure`
  to `Refusal`; `SheetContent::Chunks` gives `WriteCsv`'s output as
  `TextChunks`, which `DocumentApp` gives `DocumentFiles::Save`.
- **Paths to formats:** a path becomes a `DocumentFormat` in
  `FormatOf`; a manifest's `opens` a `DocumentFormats` in `manifest`.

## Flows

- **Typing on a cell** (R19, R24, R34): `key` → `Interaction` →
  `GridEditor::Key` (pending text, drawn) → `grid-event` `pending` →
  `AppOutbox` → `Dispatch` → `Grid::OnPending` → `EditFlow` →
  `OpenEdit(edit field, "")` → `open-edit` → `GridEditor::OpenEdit` (the
  field holds the pending text, focused) → `opened`.
- **Committing** (R10, R19, R20): Enter → `GridEditor::EditKey` (commit
  with the field's text, move, grid focused, commit text drawn) →
  `committed`, then `selected` → `OnCommit` → `EditFlow` (the text, after
  the input if `after_input`, cut at 1,024 bytes on a character
  boundary) → `DocumentSheet` → `Sheet::Commit` (staged
  recalculation, swapped in) → `SetCell` for each changed cell, the
  committed one always → `GridCopy` → one group of `set-cells` →
  `GridCells` at commit → `cells-set`; the commit text dropped.
- **A commit Spreadsheet can't hold** (R49): `Sheet::Commit` gives
  `NoMemory` → `SetCell` of the cell's shown text → `Application::Post` →
  after the turn's events, `EditFlow` decides: `Select` and `OpenEdit`
  with the commit's text, or nothing.
- **Opening** (R11, R26, R28, R29, R31): Files → `open-document` →
  `FormatOf` → `Opener(csv)` → `open` → `DocumentApp` → `DocumentFiles::Read`
  → `SheetContent::Take` (`IsText`, `ReadCsv`, staged) →
  `DocumentState::ReadDone` → `Show(DocId, title)` on `kShowDocument`,
  else `Drop()` → `Sheet::LoadAll` (every cell evaluated) → the window and every
  cell's `SetCell` in its first transaction → `cells-set`, or
  `cells-refused` → `Refused` → No memory.
- **Saving** (R27, R30, R32): Super+S → `DocumentState` → `kSettle` →
  `SheetContent::Settle` (`EndEdit`, the commit) → `Settled(doc, true)` →
  `kWrite` → `SheetContent::Chunks` (`WriteCsv`) → `DocumentFiles::Save`
  → `Saved` reset; `Settled(doc, false)` drops the Save.
- **Undo** (R23): Super+Z → `edit_menu` → `DocumentSheet` (`SheetUndo`)
  → `Sheet::Commit` of the earlier input → `Select` (ignored if the user
  moved since) → `SetCell`s.
- **Scrolling** (R13, R17, R21, R24): `scroll` → `GridView`'s `Scroller`s
  → frame; the edit field follows from `EditFieldBox`, with no app.

## State and concurrency

- **Worker:** single-threaded. `SceneTrees` owns each grid's `GridCells`
  and pending group; `GridEditor` its selection, pending edit, commit
  texts, open edit and serials; `GridView` its offsets; `AppOutbox` the
  kept grid events and answers.
- **Core:** single-threaded; `FoundApp` holds each app's formats.
- **Toolkit:** the thread of `Run` owns each `GridCopy`, held by its
  `Grid`'s node state.
- **Spreadsheet:** single-threaded; `DocumentApp` owns `DocumentState`;
  each `SheetContent` document owns its `DocumentSheet` and `EditFlow`;
  reads and saves run on the loop's thread while the worker goes on
  editing (R24).

## Errors

- **Worker:** a broken `grid` rule, a bar or edit field that isn't a field
  of the window, a cell outside the grid or a bad `texts-memfd` is a
  protocol error; a group it can't hold is `cells-refused`.
- **Core:** `invalid opens`; no opener is its Messages line, as now.
- **Toolkit:** `Error` values (`kOutOfRange`, `kTooLong`, `kTextInvalid`,
  `kNoMemory`, `kLimit`); `cells-refused` is `OnRefused(kNoMemory)`.
- **Documents library:** `ReadFailure`, `Refusal` and `errno` become its
  alerts in `DocumentState`.
- **Spreadsheet:** `ParseFailure` is `#ERROR!`; `NoMemory` from the sheet
  is R49's path, or No memory on opening; `run_spreadsheet` prints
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
    count, the serial rules of `Select` and `OpenEdit`, no `room`),
    `GridView` (R13, R17, R21 against fake clocks), `interaction` and
    `focus` (first focus, R20's keys taken from fields), `app_outbox`
    (order, coalescing, the bound, answers), `scene_tree` (groups at
    commit, refused).
  - `worker-render`: `grid` (Reference cases).
  - `display-core`: `manifest` (`opens` lists), `FormatOf`, `app_model`,
    `app_sessions` (R31).
  - `toolkit-core`, `toolkit-api`: `GridCopy` and `Grid` against a fake
    worker (R33's errors, one group outstanding, an equal `SetCell` sent,
    a refusal's cells sent again with the next group, replay on a new session, `kLimit`, `CellBox`).
  - `documents-core`, `documents-sys`, `documents-render`: the moved
    tests, `DocumentState` with `Refusal`, `kTooBig` and `kSettle`
    (Save, Save As, Close and a quit's walk waiting, going on and
    dropped), `DocumentApp` with a fake `DocumentContent` (`Show` or
    `Drop` after each `Take`, `Chunks` saved).
  - `text-editor-core`, `text-editor-render`: R43 over `DocumentApp`.
  - `spreadsheet-core`: every Value rule, error and grammar row (R2 to
    R9), R10's acceptance order, R12's 26,000 chain, cycles, CSV (R28 to
    R30, read after write byte for byte), `EditFlow` (R19, R49),
    `SheetUndo`, `Saved`, each against a failing `SheetMemory`;
    `spreadsheet-render`: `sheet window`, the run's lines, R26 and R27
    over fakes of the toolkit's worker and `DocumentFiles`.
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
| R3 | Spreadsheet (`formula_parser`) |
| R4 | Spreadsheet (`formula_parser`, `address`) |
| R5 | Spreadsheet (`evaluator`, `value`) |
| R6 | Spreadsheet (`evaluator`) |
| R7 | Spreadsheet (`evaluator`) |
| R8 | Spreadsheet (`sheet`, `dependency_index`) |
| R9 | Spreadsheet (`evaluator`) |
| R10 | Spreadsheet (`sheet`, `dependency_index`) |
| R11 | Spreadsheet (`sheet`, `sheet_content`) |
| R12 | Spreadsheet (`sheet`) |
| R13 | Scene worker core (`grid_view`, `frame`, `scene_draw`), Scene rules (`grid_geometry`) |
| R14 | Spreadsheet (`sheet`), Scene worker core (`grid_view`, `number_fit`) |
| R15 | Scene worker core (`number_fit`), Spreadsheet (`number_syntax`) |
| R16 | Scene worker core (`grid_editor`, `interaction`), Drawing and themes |
| R17 | Scene worker core (`grid_view`) |
| R18 | Spreadsheet (`sheet_window`) |
| R19 | Scene worker core (`grid_editor`, `app_outbox`), Toolkit, Spreadsheet (`edit_flow`) |
| R20 | Scene worker core (`grid_editor`, `interaction`), Spreadsheet (`edit_flow`, `document_sheet`) |
| R21 | Scene worker core (`grid_view`, `interaction`), Spreadsheet (`sheet_window`, `edit_flow`) |
| R22 | Scene worker core (`grid_editor`), Spreadsheet (`document_sheet`) |
| R23 | Spreadsheet (`sheet_undo`, `edit_menu`, `document_sheet`), Scene worker core (`grid_editor`) |
| R24 | Scene worker core (`grid_editor`, `grid_view`, `app_outbox`) |
| R25 | Spreadsheet, Bundle files and icons, Build |
| R26 | Documents library, Spreadsheet (`sheet_content`, `csv`) |
| R27 | Documents library (`document_state`), Spreadsheet (`saved`, `sheet_content`, `edit_flow`) |
| R28 | Spreadsheet (`csv`) |
| R29 | Spreadsheet (`csv`), Documents library (`kTooBig`) |
| R30 | Spreadsheet (`csv`) |
| R31 | Display core (`manifest`, `document_format`, `app_model`, `app_sessions`) |
| R32 | Documents library (`save_name`) |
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
| R43 | Text Editor, Documents library |
| R44 | Documents |
| R45 | Gates and tests |
| R46 | Gates and tests, Build |
| R47 | Smoke test |
| R48 | Documents library, Text Editor |
| R49 | Spreadsheet (`sheet`, `edit_flow`, `sheet_window`), Toolkit (`grid_copy`: the resend, `dispatch`) |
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
  `scene/grid_geometry.h` as it names `scene/`.
- **Public headers are self-contained** (`toolkit-public-include`): over
  `grid.h`, and over `<DL>/include/`, whose headers name standard headers,
  the toolkit's public headers, their own and `browse/core/files_ports.h`.
- **Apps and the documents library use only public APIs**
  (`app-include`): over `<SP>` and `<DL>`. `<SP>/core/` names standard
  headers and its own; `<SP>`'s views and `main.cc` also the toolkit's
  and `<solibre/documents/…>` headers; its tests also
  `browse/core/files_ports.h`. `<TE>` now names `<solibre/documents/…>`,
  its `core/` only `document_files.h` of them, and no `browse/` header
  outside its tests. `<DL>/core/` names standard
  headers and its own; `<DL>/sys/` also system headers and
  `<solibre/paths.h>`; its views also the toolkit's public headers and
  Files' `browse/` entry headers. `cxx-system-include` allows `<DL>/sys/`.
- **Each program speaks only its interfaces** (`program-protocol`):
  Spreadsheet and `<DL>` name no `protocol/` header.
- **No Wayland or X11** (`no-foreign-display`): also over `<SP>` and
  `<DL>`.
- **The worker opens no path** (R42, `worker-sandboxed`): its allow-list is
  unchanged.
- **Links** (audit, `edition_image.bats`, `check-bundles.sh`): `spreadsheet`
  `NEEDED` only `libc.so`, `libc++.so.1`, the toolkit and
  `libsolibre-documents.so.0`; `text-editor` the same; the documents
  library only `libc.so`, `libc++.so.1` and the toolkit, and only its
  manifest's linkers link it; `display-core` and the helpers gain none.
- **The helpers stay small** (Q5): `helper sizes` at 2,000, unchanged.
- **No path literal:** the opengrep rule covers `<SP>` and `<DL>`.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-14 | Scene worker core, Flows | `GridView` draws an `after_input` commit as the shown text then its text; `EditFlow` cuts an `after_input` commit's text at 1,024 bytes | spec-reviewer 2 (spec-6): spec R19 now says both |
