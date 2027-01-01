# Spec: spreadsheet

## Summary

Solibre gains **Spreadsheet**, a document app for entering numbers and
text and writing formulas that recalculate, saved to and opened from CSV
files. It behaves like Text Editor: one window per document, the same `File`
menu, dialogs, alerts and safe saving, and documents opened from Files. Its
sheet has a fixed 1,000 rows by 26 columns. The toolkit gains `Grid`, a
virtual two-dimensional grid drawn by the scene worker, which only views
the cells: the sheet's data, formula parser, evaluator and dependency graph
are a pure core with no UI or system calls. The toolkit also gains dialogs
and a document layer modeled on AppKit's, which Spreadsheet's documents use
(R51, R52); Text Editor's code is unchanged. gui.md changes first (R1). The
users are the user, through `make run`; app authors, through the toolkit;
and the developer, through `make smoke-test`. The user answered the open
questions on 2026-12-14, taking every recommended answer, and decided the
toolkit's dialogs and document layer on 2026-12-15.

## Scope

**In scope:**

- `docs/architecture/gui.md`, changed first (R1).
- `src/services/org.solibre.display/`: the `app` interface's version 7;
  the worker's `grid` node; the core's routing of
  `open-document` by document format (R31); the theme.
- `src/libraries/org.solibre.toolkit/`: `Grid`; `Dialog`, `PromptDialog`
  and `MessageDialog` (R51); the document layer (R52, R53).
- A new bundle `src/applications/org.solibre.spreadsheet/`.
- `config/kind-map.txt`, gaining `applications/org.solibre.spreadsheet`.
- Component docs, `docs/README.md`, the Makefile, `scripts/check`,
  `scripts/audit`, the smoke test, C++ tests, references, fuzz seeds, the
  README, and the edits to earlier specs R44 names.

**Out of scope** (decided with the user; each goes on gui.md's Deferred
list, R1):

- The clipboard (copy, cut, paste); range selection (drag, Shift+arrows)
  and fill-down.
- Inserting or deleting rows and columns, and the reference shifting this
  needs.
- Absolute references (`$A$1`), more than one sheet, and references between
  sheets.
- Number formats, cell styling, resizing columns and freezing panes.
  (A status bar is in scope since toolkit-polish R35: one label at its
  leading edge showing the selected cell's address. It shows no range extent,
  Sum, Average or Count, which wait for range selection.)
- Sorting, filtering, charts, and `.xlsx` or `.ods` import or export.
- A native file format of our own.

Also out of scope, by the user's decision of 2026-12-15 (Assumptions):
Text Editor's code, which a later run moves onto the toolkit's dialogs and
document layer; `PanelWindow` and the ready-made Open and Save choosers
of `org.solibre.file-chooser`, which the shared-file-parts runs build.

Nothing here may rule out the clipboard, range selection, `$` references
or inserting rows: R10's dependencies are kept per cell, not per formula
text, and `Grid` takes a selection as a cell so a range can follow.

## Definitions

- **gui.md, the earlier specs and their terms** (core, worker, app
  connection, window, protocol error, scale, unit, toolkit, found app,
  focused app, control, taken, can't hold, document window, untitled,
  edited, display name of a file, Save and Open windows, alerts): as
  text-editor and system-settings define them, a Spreadsheet document
  window for Text Editor's.
- **App, manifest, document, item, shortcut, quit, reopen, Spreadsheet,
  Grid, Sheet, Cell, Formula, document format, Dialog, Prompt dialog,
  Message dialog:** as `GLOSSARY.md` defines them, the last nine added with
  this spec. Text Editor's alerts are, in the toolkit, prompt and message
  dialogs.
- **Address:** a cell's column letter `A` to `Z` and row number `1` to
  `1000`, such as `B7`. In formulas letters match in either case.
- **Input:** the text a cell holds as typed or read, at most 1,024 bytes of
  text, a field's limit (toolkit-demo's `field` node); the formula bar
  shows it.
- **Range cells:** a formula's count of the cells of every range it
  holds, a range written twice counted twice; a sheet's, the sum over its
  formulas but those R3 gives `#ERROR!` for exceeding them.
- **Value:** what a cell's input means (R5): empty, a number (an IEEE 754
  double), a text, or an **error**, one of `#REF!`, `#DIV/0!`, `#NAME?`,
  `#VALUE!`, `#CYCLE!` and `#ERROR!`.
- **Shown text:** what the grid draws in a cell (R14).
- **Number syntax:** an optional `-` or `+`, then digits with at most one
  `.` among or before them (at least one digit), then optionally `e` or
  `E`, an optional sign and digits; nothing else, spaces included. Read as
  the nearest double, locale-free.
- **Editing:** the state while an edit is open, from its opening (R19) to
  its commit or cancel (R20).
- **Pending edit:** an edit start (R19) on the selected cell that hasn't
  opened yet; its **pending text** is the text typed on the grid since it
  started. A move ends it (R19).
- **Edit field:** the `TextField` an edit opens in over its cell
  ([Document window](#document-window)); the edit is in it and the
  formula bar (R21), its **fields**.
  `Now: grid-cell-editor R1, R16:` the edit field is the grid's **cell editor**,
  which the grid makes and owns, and the formula bar is the grid's **linked
  field**; the edit is in both (R21).
- **Grid event:** each thing a grid tells the app (R34). `Now: file-tracking
  R46:` the toolkit's grid input makes each one from the keys and the
  worker's `grid-pointer`, in order; no `grid-event` message crosses the
  wire, and nothing is kept for the app by the worker.
- **Line break:** CR LF, a lone CR or a lone LF, each one line break.
- **CSV field:** a field as RFC 4180 means it, one value of a record;
  distinct from a field, the text control.

## Requirements

### Documents first

- **R1:** The task's first commit after its spec and design changes only
  gui.md and the tests that quote the lines it changes: Task sequence gains
  row 10 `spreadsheet` (large: Spreadsheet, the `Grid` widget, a formula
  engine, CSV documents, Text Editor's document pieces shared) and
  `terminal` becomes row 11; Desktop's line on opening documents says the
  core picks the app by the document's format (R31); Deferred lists every Out
  of scope item above under "In spreadsheets"; the text-editing Deferred
  line's "an Edit menu" says it is a text-editing Edit menu (clipboard
  items) that stays deferred, Spreadsheet's Edit menu holding only sheet
  Undo and Redo. Row 9's "Text Editor's document pieces shared" is
  reworded by R50.
- **R50:** A later documents-only commit, before the toolkit's dialogs and
  document layer are built, changes only gui.md and the tests that quote
  the lines it changes: Task sequence row 9's "Text Editor's document
  pieces shared" becomes "the toolkit's dialogs and document layer"; the
  Layers table's Toolkit job also says it gives apps dialogs, the document
  layer (open documents, the `File` and `Edit` menus, saving) and every UI
  part more than one app could use (ADR 0021).

### Values

- **R2:** A committed input is classified: empty is an empty cell; one
  starting with `=` a formula; one in number syntax whose double is finite
  a number; any other a text. Classification never trims or changes the
  input, which is kept byte for byte.
- **R3:** A formula is parsed by [Formula grammar](#formula-grammar). An
  input that doesn't parse, nests deeper than 64 brackets and calls, or
  calls a known function with a count of arguments it doesn't take has the
  value `#ERROR!`; a run of minus signs has no bound of its own; it is committed like any input, keeping its text. So
  does a formula whose range cells would take its sheet's past
  [Limits](#limits)' when it is committed, undone, redone or read on
  opening, formulas being read row by row, each left to right; it reads
  no cell, references none for R8 and R10, so it depends on nothing and
  is in no cycle, and keeps that value until it is committed, undone or
  redone again or the document opened again. A commit of its same text
  checks the limit again, unlike R20's unchanged commit, and if the
  formula now fits evaluates it and recalculates (R10), still adding no
  undo step and leaving edited as it was. Acceptance: with 80 cells of
  column `Z` each `=SUM(A1:Y1000)` (2,000,000 range cells), committing an
  81st gives it `#ERROR!`, and so does opening a file holding all 81 to
  the last of them; that 81st as `Z81` `=SUM(A1:Z1000)`, a range holding
  itself, is `#ERROR!`, not `#CYCLE!`, and a commit to `A1` then
  evaluates `A1` and `Z1` to `Z80`, not `Z81`; with `Z81` `=SUM(A1:Y1000)`
  `#ERROR!` past the limit, clearing `Z80`, then F2 and Enter on `Z81`
  with its text unchanged, gives `Z81` its sum.
- **R4:** A reference to an address outside `A1:Z1000`, such as `AA1`,
  `A0` or `A1001`, gives `#REF!`, and so does a range with such a corner.
  A range's corners may be given in any order: `B5:A1` is `A1:B5`. A row
  number may have leading zeros: `A01` is `A1`, and `A00` gives `#REF!`.
  A name that is neither a reference nor a function's, such as `=total`,
  gives `#NAME?`, and so does a call of an unknown function.
- **R5:** Values follow [Value rules](#value-rules).
- **R6:** A division whose divisor is 0 gives `#DIV/0!`; any other result
  that isn't a finite number, such as `=10^400` or `=(-8)^0.5`, gives
  `#VALUE!`.
- **R7:** An operator or function given an error gives that error, the
  leftmost first, a range's cells read row by row, each left to right,
  but that `IF` gives only the error of what it evaluates
  and `COUNT` skips errors in ranges and references.
- **R8:** A cell is in a **cycle** when it depends on itself through its
  references as written (both of `IF`'s branches and every cell of a range
  included). Every cell in a cycle has the value `#CYCLE!`, and a formula
  reading one gets `#CYCLE!` as any error (R7). An edit that ends the
  cycle recalculates each of its cells. No cycle, of any length, hangs or
  crashes the app.
- **R9:** A formula that refers to an empty cell reads it as R5 says; a
  formula whose result is an empty cell, such as `=A1` with `A1` empty, has
  the value 0.

### Recalculation

- **R10:** A cell depends on each cell its formula references, every cell
  of a range included, empty or not. A commit, clear, undo or redo of a
  cell evaluates that cell and then exactly the cells that depend on it,
  directly or through others, each once, after every cell it depends on
  that also changed. No other cell is evaluated. Acceptance: with `A1`
  `1`, `B1` `=A1*2`, `C1` `=B1+1` and `D1` `=5`, committing `2` in `A1`
  evaluates `A1`, `B1`, `C1` in that order and not `D1`.
- **R11:** Opening a document evaluates every cell once, in dependency
  order, before its window is first shown.
- **R12:** Evaluation never recurses once per cell in a chain: a chain of
  26,000 cells, each referring to the one before, evaluates without
  exhausting the stack.

### Grid and selection

- **R13:** A document window shows [Document window](#document-window)'s
  grid of the whole sheet with column letters and row numbers as headers;
  the column headers scroll only across with the cells, the row headers
  only up and down. The grid scrolls both ways, by the wheel and touchpad
  and by a scroll bar on each axis, as a `scroll` node does (toolkit-demo
  R38 to R41). It builds and draws only the cells it shows: Q3's frame
  targets hold for a full sheet as for an empty one.
  Now: canvas-slider R22: with Shift held, a wheel notch that is only vertical
  scrolls a grid under the pointer across, down going right and up left, and
  never down or up.
- **R14:** A cell's shown text is: nothing for an empty cell; its input for
  a text; its value's shown number (R15) for a number or a formula giving a
  number; the text for a formula giving text; the error's code for an
  error. Numbers are right-aligned and the rest left-aligned, all in
  `font.body` with padding 4. Text and errors are clipped at the cell's
  edge, and each line break (Definitions) in a text shows as a space.
- **R15:** A number is shown, locale-free, rounded half away from zero,
  from the value's shortest round-trip digits, to the most significant
  digits, at most 15, whose text fits the cell less its padding: plain
  decimal (`-1234.5`, `0.001`) when 0 or 10⁻⁵ ≤ |v| < 10¹⁵, |v| being
  the value rounded to 15 significant digits, else scientific
  (`1.5E+20`, `-2E-7`); trailing zeros, a trailing `.` and a minus sign
  on zero dropped. A plain decimal whose integer part doesn't fit is shown in
  scientific instead; when not even one digit of that fits, it shows
  `###`. Acceptance: `=0.1+0.2` shows `0.3`; `=1/3` shows as many 3s as
  fit; `=10^12` in a 100-unit column shows in scientific;
  `=999999999999999.9` is scientific; `0.125` in a cell that fits
  `0.12` but not `0.125` shows `0.13`.
- **R16:** One cell is selected at a time, outlined in `grid.selection`,
  with its column's and row's headers in `grid.header.selected`. A new
  document selects `A1`, scrolled to the top left. A press on a cell
  selects it; a press on a header or past the sheet changes nothing. Keys,
  while not editing: Left, Right, Up, Down move the selection one cell;
  Tab and Shift+Tab one right and left; Enter and Shift+Enter one down and
  up. A move past the sheet's edge leaves the selection where it is. Any
  other key on the grid, Shift+arrows, Home, End, Page Up and Page Down
  included, changes nothing, except as R19 and R22 say.
  Now: file-tracking R45, R46: the toolkit moves the selection; the worker
  forwards the keys and presses and draws.
- **R17:** After each selection move, the grid scrolls the least it must to
  show the whole selected cell.
- **R18:** The address box shows the selected cell's address and the
  formula bar its input, each following every selection move and commit.

### Editing

- **R19:** Now: file-tracking R39, R45: the toolkit's grid input starts the edit and edits the field; the worker draws. An edit starts on the selected cell when, while no edit is open
  or pending:
  - printable text is typed on the grid with no Super, Alt or Ctrl held:
    the edit holds that text, replacing the input;
  - F2 is pressed, or the cell is pressed with count 2: the edit holds the
    input;
  - the formula bar is pressed: as F2, the edit to open in the formula bar.

  Until Spreadsheet opens it, the edit is pending: the grid keeps the
  focus and draws the pending text in the cell, left-aligned: in place of
  the shown text when typing started it, after the shown text otherwise.
  Typed text adds to the pending text, up to [Limits](#limits)' 1,024
  bytes, past which it is not taken, as in a full field; BackSpace
  removes its last character, an emptied one drawn as nothing, and does
  nothing when it is empty; Delete and F2 do nothing; a press on the
  selected cell, of any count, changes nothing; a press on the formula bar makes the edit open
  there; Escape drops the pending edit, the cell showing its shown text
  again. A move (R16's keys, a press on another cell) ends a pending edit
  and stands: one started by typing commits its pending text, even
  empty, to its cell (R20's commit), and one started otherwise commits
  the input with the pending text after it, cut at 1,024 bytes on a
  character boundary, an unchanged commit when there is none; either is
  told to the app as a commit with its text (R34). R16's keys end it so
  even at the sheet's edge, the selection staying. Until Spreadsheet sets
  that cell, the grid draws in it, left-aligned, what it drew during the
  pending edit: the committed text for one started by typing, the shown
  text with the pending text after it otherwise (input `=1+2` shown as `3`
  with pending `4` draws `34`). That is no pending edit, so BackSpace,
  Delete and Escape after the move act on the newly selected cell. With
  no move, the edit opens in the edit field over the cell, or the formula
  bar if pressed, holding the edit's text then all of its pending text,
  cut at 1,024 bytes on a character boundary, caret after it, that field
  taking the focus. With [Limits](#limits)' 4,096 grid events kept, the
  grid takes no key or press that would add one, as a full field takes no
  text, until the app reads them. Text typed on the grid is never lost or
  reordered, however busy the app, but by the user's own Escape, Undo or
  Redo (R23), a commit Spreadsheet can't hold (R49), which loses at most
  that commit's text, the 1,024-byte cuts above, and keys and presses not
  taken at either limit: Spreadsheet takes the grid's keys in the order
  typed, each against the cell selected when it was typed. Acceptance:
  `5`, Enter typed on `A1` within one frame commits 5 to `A1` with `A2`
  selected, and so do they with the app stopped between them and
  resumed; `5`, BackSpace, `6` while stopped opens an edit holding `6`;
  F2 on `A1` holding `=1+2`, then `4`, Enter while stopped draws `34` in
  `A1`; `5`, Enter typed on `A1000` commits 5 to `A1000`, which stays
  selected; 1,100 `a`s typed while stopped open an edit holding 1,024; with
  4,096 grid events kept, the last a clear, a press on another cell
  changes nothing, and after the app reads, one selects it.
  Now: grid-cell-editor R2, R16: the edit opens in the grid's cell editor, or in
  its linked field (the formula bar) when pressed there, by `OpenEdit` with an
  `EditPlace`; the grid makes the cell editor.
  Now: grid-editor-follow-ups R19, R25: in a right-aligned cell (`kNumber`
  or `kEnd`) the pending and commit texts above end at the end text place
  while their needed width fits the cell, and start at the text place
  otherwise, so a number that fits stays at one device pixel from the first
  key through the open edit to the commit and the set cell; a `kStart` cell's
  and an empty cell's are left-aligned as above.
- **R20:** Now: file-tracking R39: the edit field and the formula bar are plain toolkit fields the app edits. While editing, the focused one of the edit's fields takes Text
  keys (text-editor) and these, in place of toolkit-demo R23's traversal,
  R25's `submitted` and R26's `key`: Enter commits and moves down,
  Shift+Enter commits and moves up, Up and Down commit and move up and
  down, Tab and Shift+Tab commit and move right and left (R16's moves; at
  the sheet's edge they commit and the selection stays), and Escape
  cancels, restoring the input and showing it again. A press on
  either field focuses it and places the caret, as in any field. A press
  on another cell commits and selects it; a press on the edited cell's
  uncovered part, on a header or past the sheet changes nothing. A commit
  or cancel ends the edit at once, without waiting for Spreadsheet: the
  grid takes the focus and a commit's move happens, its text drawn as
  R19 says, so text typed next starts an edit on the newly selected cell.
  The window losing the focus leaves the edit open as it is. Committing
  sets the cell's input to the edit's text and recalculates (R10),
  Spreadsheet setting the cell's shown text even when it is unchanged; a
  commit that leaves the input as it was adds no undo step, recalculates
  nothing, but for R3's formula past the range cells, and leaves edited as
  it was.
  Now: grid-cell-editor R3, R4: the keys, commit, cancel and moves above are the
  cell editor's, which the grid owns; its typing joins no undo stack.
  Now: grid-editor-follow-ups R20: a press anywhere in the cell editor's box,
  its grown part included, is a press on the editor and places the caret; a
  press on a cell outside the box commits and selects it.
- **R21:** The edit is shown in a field over the selected cell and in the
  formula bar, kept in step: each edit in one shows in the other as the
  app handles it. As the grid scrolls, even while the app hangs, the
  worker keeps the edit field over its cell, clipped to the grid's cell
  area (the grid less its headers and scroll bars); scrolled wholly out
  of view it stays open and focused, and its hidden part takes no
  presses. The edit field takes at most 1,024 bytes, and a cell whose
  input holds line breaks (Definitions) starts its edit with each as one
  space.
  Now: grid-cell-editor R3, R5, R8: the edit field is the grid's cell editor,
  looking as the cell it covers (no frame, the cell's fill and font, its text at
  the grid's text place), and the grid keeps it and the formula bar (its linked
  field) in step itself.
  Now: grid-editor-follow-ups R14, R15, R16: the field keeps the cell's left
  edge and grows right to its text's width, up to the limit edge (the cell
  area's right edge or the last column's, if nearer), where its text scrolls;
  it moves with its cell and is clipped to the cell area.
- **R22:** Now: file-tracking R39: the toolkit's grid input takes the key, and the app clears the cell. BackSpace or Delete, while no edit is open or pending, clears
  the selected cell: its input becomes empty and R10 recalculates.
- **R23:** The Edit menu ([Menus](#menus)), the document layer's (R52),
  holds Undo (Super+Z) and Redo (Super+Shift+Z), acting on the document
  window that last had keyboard focus, enabled only while not editing and
  there is something to undo or redo, so while editing Super+Z undoes in the field
  (text-editor R43, R44). Each commit or clear that changes a cell is
  one undo step; Undo sets that cell's input back, Redo again, each
  selecting the cell (`Select`, so dropping a pending edit), scrolling to
  it and recalculating (R10). When the worker ignores that `Select`
  because the user moved, started an edit or typed since the app last
  heard from the grid, the selection and its pending edit stay as they
  are, and the step is still undone or redone, as R49 says of its own
  ignored `Select`. A new step drops every redo. A document keeps at
  most 100 steps, dropping the oldest. Each document window has its own undo steps, starting with none
  when it opens; Save keeps them.

  Now: toolkit-parts R54: the steps are on the document's stack (limit
  100), named `Typing` for a commit and `Clear` for a clear, each holding the
  change it made, which Undo and Redo swap back, taking no memory. Undo and
  Redo do nothing while an edit is open or pending, but the Edit items are
  not disabled by it, as they follow the stack alone.

### While the app hangs

- **R24:** While Spreadsheet is not responding or stopped, its grid still
  scrolls, showing every cell's shown text, and presses and R16's keys
  still move the selection; text typed on the grid shows as pending text
  (R19); an open edit's focused field keeps taking Text keys as any field
  does (toolkit-demo R49), and R20's keys still end the edit, so typing
  goes on, as gui.md's GUI-first goal says, until R19's limits: pending
  text past 1,024 bytes, and any key or press that would add a grid event
  once 4,096 are kept, are not taken. The address box, keeping the
  fields in step (R21), opening an edit, and each commit's new input and
  values wait for the app; when it resumes, keys typed meanwhile act as
  R19 and R20 say.

### Spreadsheet

- **R25:** Spreadsheet is the program `spreadsheet` in the built-in app
  bundle `/system/current/applications/spreadsheet.app/`, built from
  `src/applications/org.solibre.spreadsheet/` in the namespace
  `solibre::spreadsheet`, linking the toolkit, using only its public API
  and the headers of Files' folder list (`browse/`, R53), as Text Editor
  does (text-editor R18), and meeting gui-toolchain R40. Its manifest is
  `app id="org.solibre.spreadsheet" name="Spreadsheet" entry="spreadsheet" icon="spreadsheet" opens="csv"`
  (R31). It doesn't handle Settings. It keeps its sheet's cells, values
  and dependencies in its own core; `Grid` takes only shown texts by cell.
  Now: file-libraries R9: the run file includes the file-chooser library's
  entry headers and links both libraries; there is no `browse/`.
  Now: app-framework R16: it links the toolkit, the undo library and
  the app framework, names the app framework's entry headers and none of
  the file libraries', and its `main.cc` makes its windows with
  `MakeFileChoosers`.
- **R26:** Spreadsheet starts, reopens, titles its windows, and acts on its
  `File` menu, through the document layer (R52), as text-editor R19 to R21
  say of Text Editor, with
  [Menus](#menus)' items. Its documents open from `open` and Open… as
  text-editor R22 says, the file read as CSV (R28), with these changes: a
  file that isn't valid UTF-8 or holds a NUL shows Not text, even when it
  is also too big; one that doesn't fit the sheet or a cell shows Too big
  (R29); one Spreadsheet can't hold, or whose first cell sets the grid
  refuses or the toolkit can't build (R33), shows No memory, its window, if made, closed at once, as
  text-editor R22 says of `area-refused`; the window is first shown once
  every cell is evaluated (R11).
- **R27:** Save, Save As, closing and quitting act, through the document
  layer (R52), as text-editor R24, R25, R27 and R28 say, writing the sheet
  as CSV (R30). Save, Save As, Close
  Window and Quit while editing commit the edit first; when that commit
  is one Spreadsheet can't hold (R49), the Save, Save As, close or quit
  doesn't go on, and the user asks again. Edited (text-editor's
  Definitions) is: the sheet's inputs differ from the file's as last read
  or saved; an untitled one, while any cell isn't empty.

  Now: toolkit-parts R53, R54: Edited is that the document's undo stack is
  not at its clean mark, which a save, and a file read, set: retyping a
  cell's saved input leaves the document edited, and an untitled one typed
  into and emptied again is edited until undone back.

### CSV documents

- **R28:** Reading reads every RFC 4180 file as the RFC means it (source:
  research/csv-rfc-4180.md): records end at CR LF, the last one's
  optionally; CSV fields are split by `,`; a CSV field starting with `"`
  is quoted, `""` inside it being one `"`, and may hold `,`, CR and LF.
  Spaces around a CSV field are part of it, so ` "a"` is unquoted and
  keeps its space and both quotes. Beyond the RFC, leniently: records also
  end at a lone LF or CR; a `"` inside an unquoted CSV field is kept; text
  after a quoted CSV field's closing quote, before the next `,` or record
  end, is kept after it; a quote left open runs to the end of the file; a
  U+FEFF at the file's start is dropped. Record n is row n and CSV field n
  column n; each CSV field's text is its cell's input, classified by R2,
  so one starting with `=` is a formula. A file of zero bytes opens as an
  empty sheet, and the end of the file after a final record end adds no
  record.
- **R29:** A file with more than 1,000 records, a record with more than 26
  CSV fields, or a CSV field whose text (its cell's input) is over 1,024
  bytes opens nothing and shows Too big.
- **R30:** Writing writes the rows from 1 to the last holding a non-empty
  cell, each with the CSV fields of columns `A` to the last column holding
  a non-empty cell in any row, each record ending in CR LF; an empty sheet
  writes an empty file. Each CSV field is its cell's input, quoted, with each
  `"` doubled, when it holds `,`, `"`, CR or LF, or when it is `A1`'s and
  starts with U+FEFF. This is RFC 4180 but that, deliberately, a CSV field's
  other bytes are written as they are, UTF-8 and tab included, where the
  RFC's unquoted text is printable ASCII (source:
  research/csv-rfc-4180.md). Reading what was written gives every cell's
  input back byte for byte.

### Opening by format

- **R31:** A manifest's `opens` is a list of one or more document formats
  separated by single spaces, each `text` or `csv`, none twice. The core
  gives an `open-document` whose path's last segment ends in `.csv`, in any
  case, to the first found app in dock order whose manifest opens `csv`,
  and any other path to the first that opens `text`, each as text-editor
  R14 says;
  with none, it prints text-editor R14's line. This changes text-editor
  R13 and R14 and its Manifest.
- **R32:** Save As's name field holds the document's file name, or
  `Untitled.csv`, and a saved name holding no `.` gains `.csv`.

### Toolkit

- **R33:** The toolkit gains `Grid` ([Toolkit API](#toolkit-api)). A
  `Grid` holds each cell's shown text and `CellKind` as the app last set
  it; the worker holds them too, so it draws any cell it shows without
  asking the app. `SetCell` on a cell outside the grid gives
  `kOutOfRange`; a shown text over [Limits](#limits)' gives `kTooLong`;
  one that isn't valid UTF-8, or a `kNumber` one that isn't a finite
  number in Number syntax, gives `kTextInvalid`; one the toolkit can't hold gives `kNoMemory`, changing
  nothing. Each `SetCell` is sent, its text unchanged or not. The
  worker holds each transaction's cell sets of a grid whole or not at
  all: one it can't hold changes none of their cells and is refused with
  `memory`, the toolkit then calling `OnRefused` with `kNoMemory`,
  keeping those cells as the app set them and sending them again with
  the next cell sets the app makes, never at once, until they take. Cell sets the
  toolkit can't build to send are handled the same way: none of their
  cells changes on the worker, the toolkit calls `OnRefused` with
  `kNoMemory`, and it sends them again with the next cell sets, until
  they take. On a new session
  (toolkit-demo R54) the toolkit sends every cell again.
- **R34:** A `grid` node ([Scene nodes](#scene-nodes)) is a control: it has
  the focus ring and state colours, and takes the focus on a press. A
  window's first focus is its first `grid` by tree order, ahead of any
  field or text area; with none, text-editor R4's rule holds. A focused
  grid takes R16's keys, printable text, BackSpace, Delete, F2 and Escape:
  none moves the focus (toolkit-demo R23) or goes to the app as `key`
  (R26). It moves its selection itself on its keys and presses. It keeps
  each pending edit itself (R19), applying to it typed text, BackSpace,
  Delete, F2, Escape, a press on its formula bar and a move, and draws
  its pending text and each commit's text. While no edit is open, its
  formula bar takes no focus on a press, which goes to the grid as an
  edit start. `OpenEdit` opens a pending edit on the worker in one step,
  in the formula bar when it was pressed during the pending edit, the
  field taking the focus and every bit of pending text, so none is
  lost or doubled. While an edit is open, the worker ends it itself on
  R20's keys and presses, giving the grid the focus. It tells the app, in
  order, each naming the cell it happened on: each selection move; each edit start by F2, a press of count 2
  or a press on the formula bar; the whole pending text after each change
  to it; each pending edit Escape drops; each edit opened; each commit,
  of an open edit or of a pending edit a move ends (R19, an unchanged one
  included), with its committed text, before its move; each cancel; and
  each BackSpace or Delete with no
  edit open or pending, a clear (R22). The pointer over it is the arrow.
  Now: file-tracking R39, R45, R46: the grid's selection, pending edit and
  open edit are the toolkit's; the worker draws the cells and sends
  `grid-pointer` for presses.
  Now: grid-cell-editor R2, R16: `OpenEdit` takes an `EditPlace`, and the
  formula bar is the grid's linked field.
- **R51:** The toolkit gains `Dialog`, `PromptDialog` and `MessageDialog`
  ([Toolkit API](#toolkit-api)), each looking and answering as
  text-editor's Alerts say of an alert. Spreadsheet's alerts are these:
  Replace and Save changes prompt dialogs, the others message dialogs.
  Now: toolkit-parts R42: Save changes has `Don't Save` (plain), `Cancel`
  (cancel) and `Save` (default), and Replace `Cancel` (cancel) and
  `Replace` (default).
- **R52:** The toolkit gains a document layer ([Toolkit API](#toolkit-api):
  `Document`, `DocumentController`, `DocumentFiles`), modeled on AppKit's
  `NSDocument` and `NSDocumentController` (ADR 0022). For any app, over
  content the app's `Document` reads and writes, it does what text-editor
  R19 to R22 and R24 to R28 say of Text Editor's documents: the open
  documents, untitled names, titles ending ` — Edited`, the `File` menu,
  Save, Save As, closing and quitting asking to save changes, the alerts,
  and reading and saving files safely; and, for an app asking for it, an
  `Edit` menu of Undo and Redo acting on the focused document (R23). It
  names no code of an app or of Files.
  Now: app-framework R8, R9: the document layer is the public app
  framework's (`solibre::appframework`, `<solibre/app-framework/document.h>`),
  not the toolkit's; what it does is unchanged.
  Now: file-tracking R19 to R27, R33: the document layer also follows each
  document's file and keeps the recent documents, so the `File` menu has
  Open Recent after `Open…`.
- **R53:** The document layer shows the Save and Open windows through
  `FileChoosers`, a port the app gives it (Toolkit API). Spreadsheet's are
  text-editor's [Save and Open windows](../text-editor/spec.md#save-and-open-windows),
  built over Files' folder list (`browse/`) compiled into Spreadsheet as
  Text Editor's are, their name field as R32 says; the planned
  `org.solibre.file-chooser` replaces them later (Assumptions).
  Now: file-libraries R5, R6, R9: they are the file-chooser library's
  `FolderChooser` with no pins port, and Spreadsheet compiles no Files
  source; Super+Shift+G opens Go to Folder in them.
  Now: toolkit-parts R41, R61: Spreadsheet's and Text Editor's windows are
  one `files::FolderChooser`, so Spreadsheet's also show the path bar, and
  the Open window's list searches and pages by key as Text Editor's do.
  Now: adoption R1: the windows also show the pinned folders and follow
  their changes while open, from a Pins client with lead `spreadsheet: `
  (pinned-folders R39).
  Now: app-framework R10: `FileChoosers` is the app framework's
  (`appframework::FileChoosers`); `main.cc` makes the windows with
  `MakeFileChoosers(application, pins)` and Spreadsheet names no header of
  the file libraries.

### Theme

- **R35:** The shipped theme gains [Theme additions](#theme-additions);
  display-core's, scene-workers' and toolkit-demo's theme rules hold with
  them.

### Build, docs and documents

- **R36:** The edition image gains exactly the entries in
  [Edition layout](#edition-layout).
- **R37:** A no-change build runs no step of Spreadsheet or its icon;
  editing a toolkit source relinks only what links it.
- **R38:** `make run` ends showing the desktop with a Spreadsheet tile, and
  every behavior of R2 to R34 working under the host's mouse and keyboard,
  a CSV opened from Files included.
- **R39:** The README says how to open a CSV file from Files, enter a
  formula and save it, and its layout section names
  `src/applications/org.solibre.spreadsheet/` with its `docs/`.
- **R40:** `src/applications/org.solibre.spreadsheet/docs/` holds
  `README.md`, `tutorial.md`, `how-to.md`, `reference.md` and
  `explanation.md` for its users, the reference giving the formula grammar,
  value rules and errors, and no Doxyfile, as an app has no public headers
  (as Text Editor's docs); the toolkit's and the display's pages cover
  `Grid`, the `grid` node and `opens`; the toolkit's pages also cover the
  dialogs and the document layer for app authors, a how-to making a
  document app with them included; Files' pages say a `.csv` opens in
  Spreadsheet and other files in Text Editor; `docs/README.md` links the
  new pages and this spec's folder.
- **R41:** The toolkit's `Doxyfile` covers its new public headers by
  toolkit-demo R76's rules.
- **R42:** gui.md's other sections hold: no Wayland or X11 path, no
  exceptions, no new library in the core or the helpers, and the worker's
  allow-list gains no call.
- **R43:** Text Editor's code is unchanged by this task: it behaves
  exactly as text-editor R18 to R29 say, with its `.csv` documents now
  opened by Spreadsheet (R31); its reference cases draw as before but for
  `desktop scale 2`.
- **R44:** Each earlier spec requirement or section this task changes gains
  a `Now: spreadsheet R<n>` line and a change log row: text-editor's R13,
  R14, Manifest and Reference cases (`desktop scale 2`), and its
  Summary, Scope, R1 and Assumptions, with system-settings' R1 and R27,
  as "Terminal is task 10"; desktop's Manifest, Reference cases and Smoke
  test; system-settings' Edition layout (dock order) and Reference cases;
  toolkit-demo's Scene nodes, Tree rules (a `grid`'s parent), R23 (a
  `grid` first focus; Tab and Shift+Tab moving no focus on a grid or an
  open edit's fields, R20, R34; the edit field taking no focus by
  traversal while no edit is open in it), R25 (Enter and Shift+Enter on an open
  edit's fields sending no `submitted`, R20), R26 (the keys a grid and an
  open edit's fields take, R20, R34), Accessibility roles and Limits (a
  grid's cell texts, [Limits](#limits)); scene-workers' Limits, if the
  design changes how cell sets count; and each other the design finds.

### Documents library

- **R48:** Removed: the private library `org.solibre.documents` is dropped
  (user, 2026-12-15); the toolkit's dialogs and document layer (R51 to R53)
  hold what it held, and Text Editor is unchanged (R43).

### Memory

- **R49:** A commit, clear, undo or redo that Spreadsheet can't hold,
  the recalculation it causes included, leaves every cell's input and
  value, the undo steps and edited as they were. For a commit,
  Spreadsheet sets its cell's shown text again, replacing R19's drawn
  commit text, then handles every event the grid has already sent; if
  none of them is a commit, an edit start or pending text, it selects the
  cell again and opens its edit again holding the commit's text
  (`Select`, `OpenEdit`), undoing its move, and otherwise leaves the
  selection where it is. A `Select` or `OpenEdit` the worker ignores
  (Toolkit API) leaves the selection too, the commit's text then lost,
  never put into another cell.

  Now: toolkit-parts R49, R54: a commit holds its step, and the change
  prepared, before it changes the sheet, so one the stack can't hold is a
  commit Spreadsheet can't hold; an Undo or Redo takes no memory but the
  room the stack held for it, and one the stack can't hold the room for
  gives `kNoMemory` before running, the step staying.

  A `SetCell` giving `kNoMemory` leaves the sheet as it is; Spreadsheet
  sets that cell again, with its shown text then, with its next cell
  sets, until it takes.
  When the toolkit can't hold a change the worker sent, `Run` ends with
  `LastFailure()` `out of memory`, as text-editor R12 says. When the grid
  refuses a transaction's cell sets, or the toolkit can't build them,
  the toolkit calls `OnRefused` (R33), and for a group the worker holds,
  `OnHeld`. For a window's first cell sets, the first group its grid
  answers, Spreadsheet shows No memory and closes the window (R26) when
  the answer is `OnRefused`. After them, or when `OnHeld` came first, or
  when it set no cell, it does nothing on `OnRefused`: none of their cells changing,
  the toolkit sends those cells again with Spreadsheet's next cell sets,
  until they take. Acceptance: with the toolkit unable to build a
  window's first cell sets, the open shows No memory and leaves no
  window; with it unable to build a commit's cell sets, the window stays,
  `OnRefused` is called once with `kNoMemory`, and the commit's cells
  show their new texts after the next commit.

### Testing

- **R45:** Native C++ tests cover the core (R2 to R12, R28 to R30) with
  every rule of [Value rules](#value-rules) and each error; the grid node
  (R13 to R17, R24, R34) against fake clocks; the toolkit's `Grid` (R33)
  against a fake worker; the core's routing (R31); the toolkit's dialogs
  and document layer (R51 to R53) against its fake worker and fakes of
  `DocumentFiles`, `FileChoosers` and a `Document`, and its system
  `DocumentFiles` against a failing system; and Spreadsheet's editing,
  undo, documents, menus, saves and alerts (R18 to R27, R32, R49), each
  against fakes of the toolkit and the file system, failing allocations
  included.
- **R46:** The gate runs [Reference cases](#reference-cases) natively;
  `make update-references` rewrites them and the boxes files.

  Now: toolkit-showcase R45, Reference cases: a focused field's border is the
  orange `focus` token, so the `sheet-window` reference is retaken.

  Now: file-tracking switch step I2b, Reference cases: the toolkit's grid
  input opens the edit as the formula is typed, so the `sheet-window`
  reference shows the open edit field, focused and ringed, scrolled to its
  caret, with the formula in the bar, and is retaken.
  Now: grid-cell-editor R5, R7, R11: the `sheet-window` reference is retaken: the
  open edit is the grid's cell editor, styled as its cell with no ring, the
  selected cell's outline marking it.
  Now: grid-editor-follow-ups R22: the `sheet-window` reference is retaken at
  scales 1 and 2 (`sheet-window-2`) with a formula longer than its cell, the
  editor grown past it and the outline around the whole editor.
- **R47:** Boot 2 runs [Smoke test](#smoke-test)'s rows; every reference
  showing the dock is retaken with its new tile.

## Interfaces

### Formula grammar

After the leading `=`; spaces may stand between tokens, a name and its
`(` included; names and letters match in either case.

```text
formula    = compare
compare    = sum { ("=" | "<>" | "<" | ">" | "<=" | ">=") sum }
sum        = product { ("+" | "-") product }
product    = power { ("*" | "/") power }
power      = unary { "^" unary }            (left to right: 2^3^2 is 64)
unary      = "-" unary | primary            (so -2^2 is 4)
primary    = number | string | range | reference | call | "(" compare ")"
number     = digits [ "." digits ] [ exponent ] | "." digits [ exponent ]
string     = '"' { any byte but '"' | '""' } '"'
reference  = letters digits                 (R4 for one outside A1:Z1000)
range      = reference ":" reference
call       = name "(" [ argument { "," argument } ] ")"
argument   = compare | range
letters    = one or more of A-Z, a-z
digits     = one or more of 0-9
exponent   = ("e" | "E") [ "+" | "-" ] digits
name       = letters                        (a function's, or R4's #NAME?)
```

| Function | Arguments | Gives |
| --- | --- | --- |
| `SUM` | 1 to 30 | the sum of the numbers |
| `AVERAGE` | 1 to 30 | their mean; `#DIV/0!` with none |
| `MIN`, `MAX` | 1 to 30 | the least, greatest; 0 with none |
| `COUNT` | 1 to 30 | how many numbers |
| `IF` | 2 or 3 | the second when the first is true, else the third, or 0 with none |

### Value rules

| Case | Rule |
| --- | --- |
| Arithmetic, unary minus | an empty cell is 0; a text, literal or from a cell, gives `#VALUE!` |
| A range that isn't itself a whole argument of an aggregate | `#VALUE!`, such as `=A1:B2`, `=IF(A1:A2,1,2)` or `=SUM((A1:A2))` |
| Aggregates' arguments | a reference or range: numbers count, text and empty cells are skipped, errors given (R7); any other argument: its value, a text giving `#VALUE!` |
| Comparisons | give 1 or 0; numbers by value; texts by bytes, case-sensitive; an empty cell is 0 against a number, `""` against a text, and equal to another empty; a number and a text are unequal, and `<`, `>`, `<=`, `>=` between them give `#VALUE!` |
| `IF`'s condition | true when a number other than 0, false when 0 or empty; a text gives `#VALUE!`; only the branch taken is evaluated |

### App interface

Now: file-tracking R39, R45, R46: the grid's pointer and draw messages are the toolkit's grid input's, and the worker keeps its own drawing state; the menu lists cross in batches (R42).

`app`, version 7. Version 6's messages stay, and gain the `grid` node: its
cells' shown texts and `CellKind`s set by the app, in bounded messages,
only those that changed; the selection, the formula bar, opening an edit
and ending one set by the app; and from the worker, in order, each
selection move, edit start, pending text, dropped pending edit, edit
opened, commit, cancel and clear on it (R34), and each cell set refused
(R33). The `worker` interface stays at version 6, unchanged: the core
routes `open-document` by format itself (R31). The design names the
messages.

### Scene nodes

| Kind | Properties | Children |
| --- | --- | --- |
| `grid` | container less `clip` (always clipped); `rows`, `columns`; `enabled`; its selection; `bar`, a `field` node of its window, or none; its open edit's `field` node, or none | none |

Tree rules: a `grid`'s parent rules are a `field`'s. The worker places
the open edit's `field` at the edited cell's box, moved by the grid's
scroll and clipped to its cell area, whatever box its layout gives it, and
draws it and lets it take presses only while the edit is open in it
(R21), taking no focus by traversal (toolkit-demo R23) while no edit is
open in it. Its first focus and
keys are R34's, an open edit's fields' keys R20's.

Now: grid-cell-editor R1, R16 (Scene nodes): a `grid`'s `bar` is its `linked-field`,
and its open edit's `field` is the grid's own cell editor, made by the toolkit.

Now: grid-cell-editor R1 (Tree rules): a `grid` has one `field` child, its cell
editor, and any other child breaks the rule; the app makes no edit field.

Now: grid-editor-follow-ups R14, R21 (Tree rules): the worker places the open
edit's `field` at the edited cell's left edge, as wide as its text needs up to
the limit edge and never less than the cell; no message changes.

### Toolkit API

Now: app-framework R8, R10: the `Document`, `DocumentController`,
`DocumentFiles` and `FileChoosers` rows below are the app framework's
(`solibre::appframework`, `<solibre/app-framework/...>`), not the toolkit's;
their calls are unchanged, and `MakeFileChoosers` makes the choosers.

| Class | Calls |
| --- | --- |
| `Grid` | constructed with the `Application`, 1 row by 1 column until `SetSize`; `SetSize(rows, columns)`, 1 to 1,000,000 and 1 to 1,024, `kOutOfRange` outside them, a smaller size dropping the cells past it and moving a selection past it to the last row or column; `SetCell(row, column, shown, kind)`, `kind` a `CellKind`: `kStart` or `kEnd` (aligned so) or `kNumber` (at the end, fitted by R15), `kTextInvalid` for a shown text that isn't valid UTF-8 or a `kNumber` one that isn't a finite number in Number syntax; `Select(row, column)`, ignored when a move, edit start or pending text change that the app hadn't yet had when it called came first, else dropping a pending edit; `Selected()`, the selected cell as the app last heard it: the cell of the latest grid event given to it, or of its own `Select` made since; each handler below is given first the `Cell` its event happened on, and an event for a cell outside the grid's size then is dropped, its serial still counting as had for `Select` and `OpenEdit`, a dropped commit's text lost; `OnSelected(handler)`, called for the worker's moves only, never for the app's own `Select`; `SetLinkedField(field)`, the formula bar (R19, R20; Now: grid-cell-editor R16: renamed from `SetFormulaBar`); `OnStartEdit(handler(in_bar))` (Now: grid-cell-editor R16: `handler(place)`, an `EditPlace`, `kLinkedField` where `in_bar` was true) for F2 or a press of count 2 starting an edit, or, `in_bar` true, a press on the formula bar starting one or during one pending; `OnPending(handler(text))`, the whole pending text after each change, typing's first one starting an edit; `OnDropped(handler())` for Escape dropping a pending edit, or the app's `Select` during one; `OpenEdit(row, column, place, text)` (Now: grid-cell-editor R2: `place` an `EditPlace`, `kCell` for the grid's own cell editor or `kLinkedField`), opening the edit on that cell, the selected one, in `place`, the cell editor or the formula bar, or in the formula bar whatever `place` says when the pending edit was pressed there: the field holds `text` followed by the pending text the worker holds then, the pending edit ending, caret after it, and takes the focus; ignored when the worker's selected cell then isn't that cell, or when a move, or a pending edit dropped, that the app hadn't yet had when it called came first; `OnOpened(handler(in_bar))` (Now: grid-cell-editor R16: `handler(place)`, an `EditPlace`, `kLinkedField` where `in_bar` was true) when one opens, `in_bar` true in the formula bar; `OnCommit(handler(GridCommit))` for an open edit committed, or a pending edit a move ends (R19, an unchanged one included), with `GridCommit {text, after_input}`, `after_input` true when the committed text is the cell's input then `text` (a pending edit started by F2, a press of count 2 or the formula bar), before its move's `OnSelected`; `OnCancel(handler())` for Escape cancelling one; `EndEdit()`, committing an open edit with no move, answered by `OnCommit`, doing nothing with none open; `OnClear(handler())` for BackSpace or Delete with no edit open or pending (R34); `OnRefused(handler(error))` (R33), given no cell; `OnHeld(handler())` when the worker holds a group of the app's cell sets, whole (R49), given no cell; `SetEnabled`. `Select` or `OpenEdit` on a cell outside the grid, and `SetLinkedField` with a field outside the grid's window, and `OpenEdit` with `kLinkedField` and no linked field, give `kOutOfRange`; a second `Grid` placed in one window gives `kLimit` and isn't placed. Column headers are letters `A` to `Z` then `AA` onwards, row headers numbers from 1. Default look: columns 100 units, rows 24, row headers 48 wide; role `grid`. Now: file-tracking R39, R45, R46: the toolkit's grid input makes the moves and edit starts and holds the pending text, not the worker, and no event carries a serial; the toolkit applies `Select` and `OpenEdit` against its own state, in order with the events it gave |
| `Application` | `Quit(code)` closes every window of the app, then ends `Run` with `code` once the turn ends; the first code stands |
| `Dialog` | (Now: toolkit-parts R12, R37 to R40: each button has a `ButtonRole` (plain, cancel, default, destructive); Enter presses the default button and does nothing with none, in place of the last; Escape, the close button, Super+W and the owner closing answer with the cancel button, or none, which answers none; `owner` is a `std::optional<std::reference_wrapper<Window>>`, sent as the dialog window's `owner`, so the dialog stays above it, and an owner that is not a normal window of an earlier turn is `kOutOfRange`; a destructive button is filled `button.destructive.fill`; the one `MessageDialog` button is both cancel and default, and `OnDismissed` hears every close but `Close()`; Now: basic-widgets R30, R35, R37, R38: `InputDialog` and `ProgressDialog` are subclasses too, with sizes of their own, 420 × 208, and 420 × 178 or 130 without a button, 14 more of each with a percentage, and the progress dialog's buttons and ways out are its own) the abstract base of `PromptDialog` and `MessageDialog`: a short exchange with the user in an ordinary window of the app, 420 × 160, not resizable, owned by a `Window`, or by the app when none is given; the window titled as `Show` says, holding its text wrapping in `font.body`, then its buttons in a row aligned `end`, the last the default, which Enter presses; Escape, its close button and Super+W answer with its cancel button, and do nothing when it has none. An answer closes it, then calls its handler, always in a later turn than `Show`. It closes unanswered when its owner closes, or by `Close()`; `Raise()`. `Show`'s `owner` is a `Window *`, null for the app; `Show` gives `std::expected<std::reference_wrapper<PromptDialog>, Error>` (or `MessageDialog`), the application owning the dialog, as a window: a reference to one is not used after it closes. Its errors: `kNotConnected` before `Connect`, `kOutOfRange` for the button rules, or the error `CreateWindow` gives when the display refuses the window; with an error nothing is shown and no handler is ever called |
| `PromptDialog` | (Now: toolkit-parts R39: `PromptDialog<T>::Show(application, owner, title, text, std::vector<DialogButton<T>>)`, each button a title, a role and a value of the app's own type, a cancel button having none, and `OnAnswer(handler(std::optional<T>))`, none for nothing chosen) asks and waits for an answer: `PromptDialog::Show(application, owner, title, text, buttons, cancel)`, 1 to 3 buttons, each 1 to 64 bytes of display text, `cancel` the index of the cancel button or none, `kOutOfRange` otherwise; `OnAnswered(handler(index))` |
| `MessageDialog` | tells something: `MessageDialog::Show(application, owner, title, text, button)`, `button` its one button, 1 to 64 bytes of display text, `kOutOfRange` otherwise, `OK` by default, which is also its cancel button; `OnDismissed(handler())` |
| `Document` | the app's subclass, one per open document, which the `DocumentController` makes by the app's factory and owns: `Read(FileBytes)`, staging the content or giving a `Refusal`, `kNotText`, `kTooBig` or `kNoMemory`; `Show(title)`, making its window and giving it as `std::expected<std::reference_wrapper<Window>, Error>`, the error the display's refusal; the controller then titles, raises and closes that window and takes its close button and focus; `Write()`, the content as `TextChunks`; `Saved()`, called once the file took what `Write` gave, nothing by default; `Settle(done)`, ending any edit open in the window, `done(true)` to go on or `done(false)` to drop the action, called once, from the event loop, never inside the call (R27); `CanUndo()`, `CanRedo()`, `Undo()`, `Redo()`, false and nothing by default. It has an undo stack (`UndoStack()`), whose clean mark is the document's edited state, and tells the controller `Refused()` when its window's content is refused, which shows No memory and closes the window |
| `DocumentController` | `DocumentController(application, files, choosers, make, options)`: `files` a `DocumentFiles`, `choosers` a `FileChoosers`, `make` the factory of the app's `Document`, `options` the alerts' title, Not text's and Too big's texts, the Save window's name for an untitled document, the extension a saved name with no `.` gains (none by default), and whether to add the `Edit` menu; `Start()` hears `open`, `reopen` and `quit`, adds the `File` menu, and the `Edit` menu if asked, before any menu of the app's, and starts as text-editor R19 says (Now: toolkit-parts R37: gives `std::expected<void, Error>`, the display's error when the first window can't be made; before, false). Undo and Redo act on, and are enabled as `CanUndo()` and `CanRedo()` say of, the document whose window last had keyboard focus |
| `DocumentFiles` | the port that reads and writes documents' files: `Read(path)` as text-editor R22 reads, giving `FileBytes` (the bytes and the file's identity) or a `ReadFailure`: `kNotAFile` (Not a file), `kNoMemory` (No memory) or an `errno` (Open failed with its `strerror`); `Save(path, chunks, replace)` as R24 and R25 write; `Exists(folder, name)`. `SystemDocumentFiles(most_bytes)` gives the system's, a file over `most_bytes` read as the `ReadFailure` `kNoMemory`; `IsText(bytes)`, whether bytes are valid UTF-8 holding no NUL |
| `FileChoosers` | (Now: toolkit-parts R41: a chooser answers once, after its window has gone: `OpenAnswered(std::optional<std::string> path)` or `SaveAnswered(std::optional<SaveTarget>)`, none for nothing chosen, Escape, the close button, Super+W or `Close`; `Saved`, `Opened`, `Escaped` and `Closed` are gone, and the layer drops the chooser in the answer) the port an app gives for the Save and Open windows: `Make(answers)` gives a `FileChooser`, which `ShowSave(name, folder, path)` or `ShowOpen(folder, path)` shows, false when the display refuses, beginning as text-editor's Save and Open windows say; `Raise()`; `Close()`. It answers a save (the folder and name), an open (the path) or an escape; after `Close()`, it answers its close in the next turn |

Now: adoption R11, R12: the document layer names no text. `Write()` gives
`Chunks` (once `TextChunks`) and `Read` may refuse with `kUnreadable` (once
`kNotText`); `DocumentOptions::unreadable` (once `not_text`) holds the
words after the quoted name, ` can't be opened because this app can't read it.`
by default, and the untitled name defaults to `Untitled`. `IsText` stays for
the apps that read text.

### Document window

800 × 560 units, minimum 400 × 240, resizable; a column of:

- a row, padding 8, gap 8: the address box, a label 64 wide; the formula
  bar, a `TextField` filling the rest, the `Grid`'s `SetFormulaBar`;
- a `Column` filling the rest (stretching its children), holding the
  `Grid`, 1,000 × 26, which grows to fill it, and after it the edit
  field, a `TextField` always in the window and 0 high, which the worker
  places, shows and hides ([Scene nodes](#scene-nodes), R21).

Now: grid-cell-editor R10: the second bullet holds the `Grid` alone: Spreadsheet
makes no edit field, the grid owning its cell editor, and the formula bar is set
with `SetLinkedField`.

The grid has the focus when the window is shown (R34).

Now: adoption R16: the first row is the toolkit's `Toolbar` (40 high, padding
0 8, gap 8, centered across, no edge line) of the same two parts in the same
order; the address box stays 64 wide and the formula bar grows to the rest.
The `sheet window` reference, the `sheet-boxes.txt` boxes and the smoke
references `sheet-sums`, `sheet-edited`, `sheet-hung` and `sheet-resumed`
are retaken for it.

Now: toolkit-polish R35, R45: the window ends in a full-width, small status
bar, 22 high, with its edge line, below the grid. It holds one `Label` at the
leading edge showing the selected cell's address, such as `B7`, following every
selection move. The toolbar's address box stays, as R18 says.

### Menus

`File` as text-editor's File menu; `Edit`: `Undo` (Super+Z), `Redo`
(Super+Shift+Z) (R23); both the document layer's (R52).

Now: toolkit-parts R50, R53: the `Edit` items are the toolkit's ready-made
ones, reading `Undo <name>` and `Redo <name>` of the step they run.

### Alerts

As text-editor's Alerts, as the toolkit's dialogs (R51), titled
`Spreadsheet`, with Not text's text
`“<name>” can't be opened because it isn't UTF-8 text.`, and:

| Alert | Text | Buttons |
| --- | --- | --- |
| Too big | `“<name>” can't be opened because it has more than 1,000 rows, more than 26 columns, or a cell over 1,024 bytes.` | OK |

Now: adoption R13: Not text is the toolkit's refusal as unreadable
(`kUnreadable`), worded by Spreadsheet's `DocumentOptions::unreadable`; the
text is unchanged.

### Manifest

desktop's Manifest's `opens`: a list of one or more of `text` and `csv`
(R31); an empty list, another value, or one twice, is `invalid opens`.

### Theme additions

| Kind | New |
| --- | --- |
| Colour role | `grid.fill`, `grid.line`, `grid.header.fill`, `grid.header.text`, `grid.header.selected`, `grid.selection`, `grid.fill.disabled`, each mapped to an existing token the design names |

Accessibility roles gain `grid`.

### Limits

| Limit | Value |
| --- | --- |
| A grid cell's shown text | 256 bytes; Spreadsheet cuts a longer one at a character boundary |
| Grids | 1 per window |
| A grid's shown texts | none but memory (R33); not counted in toolkit-demo's 256 KiB of a window's text |
| One cell set | 256 cells and 8,192 bytes of shown text; one cell set, and each selection, edit opening or edit ending the app asks for, is one of scene-workers' 4,096 pending changes, so a full sheet's 26,000 cells take 102 to 813 sets, within one transaction |
| A sheet's range cells | 2,000,000 (R3) |
| A cell's input | 1,024 bytes (Now: grid-cell-editor R3: also the cell editor's, the grid's own) |
| A pending edit's pending text | 1,024 bytes (R19) |
| Grid events kept for the app | 4,096 per app, coalesced as Definitions say (R19) |
| Formula nesting | 64 brackets and calls (R3) |
| Undo steps | 100 per document (R23) |

### Messages

| Program | Text | Then |
| --- | --- | --- |
| spreadsheet | `spreadsheet: cannot connect to the display` | exit 1 |
| spreadsheet | `spreadsheet: cannot make the window`, as text-editor's line | exit 1 |
| spreadsheet | `spreadsheet: <cause>` (`Application::LastFailure()`) | exit 1, after `Run` |

Now: adoption R1: two more lines. `spreadsheet: cannot reach the
pinned-places service; keeping the pinned folders in memory` is said once
in the app's life and it carries on (pinned-folders R32), and
`spreadsheet: cannot watch the pinned-places config` is said when the loop
refuses the watch, and it carries on (config R10).

### Edition layout

Owned by uid and gid 0:

```text
applications/spreadsheet.app/                         dir 0755
applications/spreadsheet.app/spreadsheet              file 0755
applications/spreadsheet.app/manifest.kdl             file 0644
applications/spreadsheet.app/icons/                   dir 0755
applications/spreadsheet.app/icons/spreadsheet-1x.pam file 0644
applications/spreadsheet.app/icons/spreadsheet-2x.pam file 0644
```

The icon is an original SVG holding no text, rasterized as desktop R43
says. Its tile is the dock's second, after Files, `Spreadsheet` sorting
before `System Settings`.

### Reference cases

| Case | Draws |
| --- | --- |
| `grid` | 400 × 240 at scales 1 and 2: headers, a number, a text, an error (`#DIV/0!`), a clipped text, the selection, both scroll bars; no `###`, which a 100-unit column never needs (R15; `number_fit`'s own tests cover it) |
| `sheet window` | a document window with a committed cell, editing a formula, the field over its cell and the same text in the formula bar (Now: grid-cell-editor R11: the cell editor over its cell, styled as the cell; Now: grid-editor-follow-ups R22: at scales 1 and 2, the formula longer than its cell and the editor grown past it, outlined whole) |
| `desktop scale 2` | as before, with five tiles |

### Smoke test

Before boot 2's rows, the smoke test writes
`/users/user/downloads/sums.csv`, `app:app` 0600, holding `1` CR LF `2`
CR LF `=SUM(A1:A2)` CR LF. These rows follow `editor quit`:

| Label | Sends | Passes when |
| --- | --- | --- |
| `sheet open` | a click on Files' tile; Files' sidebar `Downloads`; a double click on `sums.csv` | `sheet-sums` (titled `sums.csv`, `A3` showing `3`) within 30 seconds |
| `sheet edit` | a click on `A1`; `5`, Enter | `sheet-edited` (`A3` `7`, ` — Edited`) within 5 seconds |
| `sheet hung` | `SIGSTOP` to Spreadsheet; `4`, Enter on `A2` (Enter left it selected); then `SIGCONT` | before `SIGCONT`, `sheet-hung` (`A2` showing `4` as R19's commit text, `A3` selected) within 5 seconds; after it, `sheet-resumed` (`A2` `4`, `A3` `9`) within 5 seconds |
| `sheet save` | Super+S | within 5 seconds the file holds `5` CR LF `4` CR LF `=SUM(A1:A2)` CR LF |
| `sheet quit` | Super+Q | within 5 seconds its window gone, no `spreadsheet:` line in the kernel log |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor or
  limit lowered, as desktop Q1 says, over the new and changed C++.
- **Q2:** The audit's harnesses cover version 7 of `app` by
  seat-helper-split Q2's rules, and the manifest harness `opens`' list; two
  more take any bytes of at most 64 KiB, one as a formula (R3 to R9), one as
  a CSV file (R28, R29).
- **Q3:** Native measurements the audit runs, at scale 2, the document
  window at 800 × 560:
  - reading a CSV of 1,000 × 26 numbers and evaluating every cell, at most
    100 ms; the worker's first frame of that sheet within 100 ms of its
    first transaction's arrival;
  - 200 scroll steps across and down a full sheet and 200 selection moves,
    each frame with a p95 of at most 33.0 ms;
  - in a sheet where every cell depends on `A1`, once as a chain (each
    cell referring to the one before, in row order) and once directly,
    100 commits to `A1`, after one more not counted, each recalculated
    with a p95 of at most 20 ms, and the worker's frame showing the new
    values within 100 ms of the commit;
  - over ranges, in a sheet of numbers in `A1:A1000`, `B1:B1000` each
    `=SUM(A1:A1000)` and row n of `C` `=SUM(A1:An)`, 100 commits to `A1`
    measured so, each recalculated with a p95 of at most 50 ms, and the
    worker's frame within 100 ms of the commit as above;
  - reading a CSV at Limits' range cells, 80 cells of column `Z` each
    `=SUM(A1:Y1000)` and numbers elsewhere, and evaluating every cell, at
    most 200 ms.

  Each figure is printed, and a higher one fails.
  Now: steadier-speed-checks R5, R9, R10: a single-sample figure is the minimum of five runs after a warm-up, and a figure fails only above its target × 1.10.
- **Q4:** desktop Q3, Q4 and Q8 hold, boot 2's with this task's rows, and
  `make smoke-test` meets desktop Q5's 7 minutes.
- **Q5:** Each helper still holds at most seat-helper-split Q3's 2,000
  lines.
- **Q6:** Every new or changed file passes its guide's linters; the
  manifest, SVG, PAM and CSV files go on the scripts' `# No guide` lines.

## Constraints

- As desktop's Constraints say: C++23 on musl with `-fno-exceptions`,
  `-fno-rtti` and `std::expected`; vendored code pristine; zero legacy
  folders, with paths only from `config/paths.kdl`; incremental builds.
- The formula parser, evaluator, dependency graph and CSV reader and writer
  are a pure core with no UI or system calls, in a `core/` folder as the
  earlier designs' cores are (desktop's and display-core's designs).
- Names follow ADR 0003; "service", never server or daemon; tests are C++,
  with no shell tests.

## Assumptions

- Now: file-tracking R39: the toolkit, not the worker, edits the grid's fields.
- The address box only shows the address; typing an address to jump there
  comes later.
- A text cell can't hold an input in number syntax or starting with `=`;
  a way to force text, such as a leading `'`, comes later.
- Errors are left-aligned, as text.
- A cell whose input holds line breaks keeps them until an edit commits
  (R21), since the edit field holds one line.
- Unattended decision (spike review): a sheet holds at most 2,000,000
  range cells; a formula that would take it past them is `#ERROR!`,
  formulas read on opening row by row (R3), so a commit or an opening
  reads a bounded number of cells. Not chosen: no limit, where 26,000
  formulas over the whole sheet take minutes; refusing such a file as Too
  big, which a sheet saved past the limit by later edits would hit;
  caching range sums, which bounds evaluation but not finding dependents.
- Undo restores inputs, not values: values are recalculated (R23).
  Now: toolkit-parts R2, R54: the values swapped back are those the sheet
  showed before the change, which recalculating its inputs gives.
- Whether the existing undo code fits cell edits is the design's to say:
  the worker's area undo serves edits inside text, not a sheet's steps.
- Unattended decision: while the app hangs, the grid draws text typed on
  it as pending text and open fields keep taking typing (R19, R24), per
  gui.md's GUI-first goal. Not chosen: typing on the grid waiting for the
  app, recorded in gui.md as an exception.
- User decision (2026-12-15): any widget or UI behavior more than one app
  could use goes in the toolkit, following macOS, Windows, Qt and
  SerenityOS when unsure (ADR 0021); so the toolkit gains the dialogs, as
  the shared-file-parts brief names them, and a document layer modeled on
  AppKit's (ADR 0022), and no private library is made (R48). Not chosen:
  the earlier unattended decision of a private library
  `org.solibre.documents` shared by Text Editor and Spreadsheet.
- User decision (2026-12-15): Text Editor is not changed by this task;
  the shared-file-parts runs' adoption step moves it onto the toolkit's
  dialogs and document layer, and no other run changes its file dialog
  meanwhile. Until then the toolkit and Text Editor each hold a document
  flow, an accepted temporary state.
- User decision (2026-12-15): Spreadsheet's Save and Open windows compile
  Files' `browse/` into Spreadsheet, as Text Editor's do (R53), an accepted
  temporary state until the adoption step gives every app
  `org.solibre.file-chooser`'s ready-made choosers through `FileChoosers`.
- A dialog's owner ties only its lifetime: it stacks as an ordinary
  window, as Text Editor's alerts do; keeping a window above its owner is
  the display work of the shared-file-parts runs' `PanelWindow`.
  Now: toolkit-parts R12, R37: a dialog is kept directly above its owner,
  raised with it.
- Unattended decision (design): the toolkit gains no undo stack yet; its
  `Edit` menu acts through `Document`'s undo calls, and Spreadsheet keeps
  its own undo steps (R23, ADR 0022). Not chosen: a toolkit `UndoStack`
  under Spreadsheet's steps, which would allocate outside the sheet's
  memory port (ADR 0020) and can't give R27's edited.
  Now: toolkit-parts R54, R58: Spreadsheet's steps are on a toolkit
  `UndoStack`, allocating through the toolkit's `MemoryPort` (ADR 0026),
  and `SheetUndo` is gone.
  Now: app-framework R2, R31: the stack is the undo library's
  `undo::UndoStack`, allocating through the memory library's `MemoryPort`
  (ADR 0034, 0036).
- Unattended decision: a commit Spreadsheet can't hold leaves the sheet
  as it was and its cell's shown text set again; Spreadsheet first
  handles every event already sent, and reopens the edit only when no
  later commit, edit start or pending text came, else leaves the
  selection, so later input is never lost (R49). Not chosen: ending the
  app with `out of memory`; an alert; reopening at once, dropping later
  typing.
- Unattended decision: a move ending a pending edit is told to the app
  as `OnCommit` before its `OnSelected`, an unchanged F2 commit
  included (R19, R34), so the app never infers commits. Not chosen: only
  `OnSelected`, the app inferring the commit from earlier events.
- Unattended decision: the worker keeps an open edit's field over its
  cell, clipped to the grid's cell area, as the grid scrolls (R21). Not
  chosen: the field staying put; scrolling blocked while editing.
- Unattended decision (spike review): the worker alone places the open
  edit's field, at the edited cell's box, whatever its layout; the app
  keeps the edit field in its window always, so opening an edit adds no
  node (Scene nodes, Document window). Not chosen: the app laying the
  field at a `CellBox` the toolkit gives, two owners of one box.
  Now: grid-editor-follow-ups R14, R21: the box is the cell's left edge to its
  text's width up to the limit edge, never less than the cell.
- Unattended decision (spike review): R16's keys end a pending edit with
  its commit even at the sheet's edge, as they commit an open edit there,
  the selection staying (R19, R20). Not chosen: the key doing nothing at
  the edge, the pending edit kept, so Enter on `A1000` seems ignored.
- Unattended decision (spike review): a `SetCell` the toolkit can't hold
  is made again with Spreadsheet's next cell sets (R49). Not chosen:
  ending the app with `out of memory`, losing every unsaved document;
  ignoring it, the grid showing a value the sheet no longer has.
- Unattended decision: a file both not text and too big shows Not text
  (R26). Not chosen: Too big first.
- Unattended decision: a plain number too wide for its cell falls back to
  scientific before `###` (R15). Not chosen: `###` at once.
- Unattended decision: Up and Down while editing commit and move; after a
  commit or cancel the grid has the focus (R20). Not chosen: Up and Down
  doing nothing; the focus staying in the formula bar.
- Unattended decision: during a pending edit, the worker applies BackSpace
  to the pending text and sends the app the whole pending text; text typed
  after F2 or a double press adds to the input; Escape drops a pending
  edit; BackSpace on empty pending text does nothing (R19, R34). Not
  chosen: sending BackSpace to the app as its own key (`OnClear` with the
  key); text typed after F2 replacing the input; Escape changing nothing.
- The user decided on 2026-12-14 that the grid and an open edit's fields
  take R16's and R20's keys in place of toolkit-demo R23, R25 and R26
  (R44), with no key to commit without moving and no line break in a cell.
- Unattended decision: a press on the formula bar starts a pending edit as
  F2 does, the edit opening in the bar with the caret at its end (R19);
  a press on it during a pending edit opens that edit there. Not chosen:
  the bar taking the focus at once with the caret at the press, which
  races typed text and the bar's stale input while the app is busy; the
  press committing the pending edit first.
- Unattended decision: the worker ends an open edit itself on R20's keys
  and presses, moving at once, and `OpenEdit` hands over the pending text
  in one step (R20, R34); a commit Spreadsheet can't hold may reopen its
  edit (R49). Not chosen: the app ending each edit, which leaves keys typed
  after Enter in a field about to close.
- Unattended decision (design): `OnCommit` gives `GridCommit {text,
  after_input}`, `after_input` true for a pending edit started by F2, a
  press of count 2 or the formula bar that a move ended, whose committed
  text is the cell's input then `text`, as only the app holds inputs (R25).
  Not chosen: the toolkit composing it from `OpenEdit`'s text.
- Unattended decision (design): `SetCell`'s alignment is a `CellKind`,
  `kStart`, `kEnd` or `kNumber`; a `kNumber` cell's shown text is the
  value's shortest round-trip digits, which the worker rounds, half away
  from zero, to the most that fit (R15); one that isn't a finite number in
  Number syntax gives `kTextInvalid`. Not chosen: the app measuring text,
  which has no fonts.
- Unattended decision (design): with 4,096 grid events kept for an app that
  can't take them, the grid takes no key or press that would add one, as a
  full field takes no text, until the app reads (R19, R24); pending text
  takes at most 1,024 bytes. Not chosen: no bound; dropping events.
- Unattended decision (spec review): until Spreadsheet sets its cell, a
  commit a move made of a pending edit started by F2, a press of count 2
  or the formula bar draws the shown text with the pending text after it,
  as during the pending edit; that commit's text, and an opened edit's
  text with its pending text, are cut at 1,024 bytes on a character
  boundary (R19). Not chosen: drawing the pending text alone; drawing
  nothing new; refusing pending text that would make them too long.
- Unattended decision (design): the worker holds one transaction's cell
  sets of a grid whole or not at all, refusing them together (R33). Not
  chosen: an answer per set.
- Unattended decision (design review): a Save, Save As, close or quit
  whose first commit Spreadsheet can't hold doesn't go on (R27, R49).
  Not chosen: going on without the edit, which loses its text; ending
  the app with `out of memory`.
- Unattended decision (spec review): cell sets the toolkit can't build are
  a refusal, `OnRefused(kNoMemory)` called, so an opening's first ones
  show No memory and close the window, as a refused one does (R26, R33,
  R49). Not chosen: retrying them before the window is first shown, which
  may never end; showing the window with empty cells until the next
  change.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-14 | Scope, App interface, Q2 | The `worker` interface stays at version 5; harnesses cover `app` version 6 alone | architecture-reviewer 1 (design-1): the core routes by format itself, so no worker message changes |
| 2026-12-14 | R33, R49 | The toolkit keeps a refused cell set's cells as the app set them and sends them again with the next cell set; every `SetCell` is sent, unchanged text included | architecture-reviewer 2 and 9 (design-1): one owner for R49's resend; an unchanged commit's drawn text must be dropped |
| 2026-12-14 | R27, Assumptions | A Save, Save As, close or quit whose commit Spreadsheet can't hold doesn't go on | architecture-reviewer 3 (design-1): the wait must always end |
| 2026-12-14 | R33, App interface, Toolkit API, Assumptions | `SetCell` takes a `CellKind` (`kTextInvalid` for a bad number); `OnCommit` gives `GridCommit` | architecture-reviewer 13 (design-1): the table now matches the design's decisions |
| 2026-12-14 | R39 | The README's layout section also names `src/libraries/org.solibre.documents/` | project-docs-reviewer 4 (design-1) |
| 2026-12-14 | Definitions, R19, R24, Limits, Assumptions | Grid event defined; pending text holds at most 1,024 bytes and, with 4,096 grid events kept, the grid takes no key or press that would add one, both excepted from "never lost", with acceptance lines | architecture-reviewer 10 (design-1) and the design's kept-events and pending-text decisions; spec-reviewer 1 (spec-6) |
| 2026-12-14 | R19, Assumptions | An `after_input` commit draws the shown text with the pending text after it until Spreadsheet sets the cell; it and an opened edit's text are cut at 1,024 bytes | architecture-reviewer 13 (design-1) `GridCommit`; spec-reviewer 2 (spec-6) |
| 2026-12-14 | R33, R49, Assumptions | The worker holds a transaction's cell sets of a grid whole or not at all, refusing them together | the design's whole-group decision (design-1); spec-reviewer 3 (spec-6) |
| 2026-12-14 | R15, Assumptions | Numbers round half away from zero from their shortest round-trip digits, with an acceptance line | the design's `number_fit` decision (design-1, ADR 0019); spec-reviewer 4 (spec-6) |
| 2026-12-14 | R33, App interface | "kind" of a cell written `CellKind`, the glossary's Kind being a bundle's | spec-reviewer 5 (spec-6) |
| 2026-12-14 | R19, R34 | A press on the formula bar during a pending edit makes the edit open in the bar even when the app asked for the edit field first | spike: the app's `OpenEdit` can be sent before it sees the bar press |
| 2026-12-14 | Change log | The spike's rows for R3 (a 600-value bound) and R36 (static linking) removed: neither changed the spec; R3 and R36 stand, and the rebuild builds the shared object | spec-reviewer 17, 18, architecture-reviewer 6 (spike-1) |
| 2026-12-14 | R19, R20, Assumptions | R16's keys end a pending edit with its commit at the sheet's edge, the selection staying, as for an open edit, with an acceptance line | spec-reviewer 11, architecture-reviewer 6 (spike-1): R16 and R19 disagreed at the edge |
| 2026-12-14 | R34, Toolkit API | `OpenEdit` opens in the formula bar when the pending edit was pressed there; `OnOpened` says whether | spec-reviewer 12 (spike-1): the entry contradicted the change above |
| 2026-12-14 | Toolkit API | A `Grid` is 1 × 1 until `SetSize` | spec-reviewer 13 (spike-1): the default size was unstated |
| 2026-12-14 | Definitions, R3, Limits, Q3, Assumptions | Range cells defined, at most 2,000,000 a sheet, a formula past them `#ERROR!`; Q3 gains a range-heavy commit and an opening at the limit; the "no sheet-wide limit" assumption removed | spec-reviewer 16, security-reviewer 3, performance-reviewer 2 (spike-1): the work was unbounded |
| 2026-12-14 | Q3 | Commits measured are 100 after one more not counted | performance-reviewer 4 (spike-1): 20 commits gave a noisy p95 |
| 2026-12-14 | Scene nodes, Tree rules, Document window, Toolkit API, Assumptions | The worker alone places the open edit's field at its cell; the app keeps the field always; `CellBox` removed from the Toolkit API | architecture-reviewer 4 (spike-1): two owners of the field's box; resource-leak-reviewer 3: no node to add at an edit's opening |
| 2026-12-14 | R34, Toolkit API | Every grid event names its cell, and each handler is given it; `Selected()` is the cell the app last heard of; an event outside the grid's size is dropped | bug-reviewer 1, security-reviewer 6 (spike-1): acting on the app's own selection committed to the wrong cell |
| 2026-12-14 | R33, Toolkit API | `SetCell` gives `kTextInvalid` for a shown text that isn't valid UTF-8 | security-reviewer 4 (spike-1) |
| 2026-12-14 | R49, Assumptions | Spreadsheet makes a `SetCell` that gave `kNoMemory` again with its next cell sets | bug-reviewer 8 (spike-1): a failed `SetCell` was unspecified |
| 2026-12-14 | Limits | A cell set also holds at most 8,192 bytes of text; the app's selection, edit opening and ending each count as a pending change | design: `set-cells` is inline only; security-reviewer 2 (spike-1): grid calls were unbounded |
| 2026-12-14 | Formula grammar, Value rules | A space may stand between a name and its `(`; a range bracketed or in another call is not an aggregate's argument | bug-reviewer 12, 13 (spike-1) |
| 2026-12-14 | R3 | A formula past the range cells limit references no cell for R8 and R10: it depends on nothing and is in no cycle, with an acceptance line for one whose range holds itself | spec-reviewer 1 (spec-8): R3 and R8 gave such a cell different errors |
| 2026-12-14 | Q3 | The range row's commits also have the worker's frame within 100 ms | spec-reviewer 2 (spec-8) |
| 2026-12-14 | R44, Tree rules | The edit field takes no focus by traversal while no edit is open in it | project-docs-reviewer 1 (spec-8): toolkit-demo R23's Shift+Tab reached the hidden field |
| 2026-12-14 | R49 | Cell sets the toolkit can't build are sent again with the next cell sets, as refused ones are | architecture-reviewer 3 (design-4): `GridCopy::TakeGroup` can fail |
| 2026-12-14 | R26, R33, R49, Assumptions | Cell sets the toolkit can't build are a refusal: `OnRefused(kNoMemory)` is called; a window's first ones show No memory and close the window; later ones change nothing in Spreadsheet and are sent again, with an acceptance line | spec-reviewer 1 (spec-9): a build failure while opening was unspecified |
| 2026-12-14 | R3, R20 | A commit of the same text to a formula past the range cells checks the limit again, evaluating it if it now fits, with no undo step; acceptance line. Unattended decision: re-check. Not chosen: keeping `#ERROR!` until the text changes | bug-reviewer 2, spec-reviewer 3 (spike-2): F2, Enter couldn't retry a formula once room was free |
| 2026-12-14 | R49, Toolkit API | `OpenEdit` names its cell and is ignored when the worker's selection isn't that cell; an ignored `OpenEdit` loses the commit's text, never putting it in another cell | bug-reviewer 1 (spike-2): R49's reopen could open on the cell the user had moved to, after an ignored `Select` |
| 2026-12-14 | Toolkit API | A grid event dropped for a cell outside the grid's size still counts as had; a dropped commit's text is lost | bug-reviewer 5 (spike-2) |
| 2026-12-15 | Summary, Scope, Definitions, R48, R36, R39, R40, R41, R45, Edition layout, Assumptions | The private library `org.solibre.documents` is dropped: no bundle, no edition entries, no docs or `Doxyfile` of its own; the toolkit's pages and `Doxyfile` cover the dialogs and the document layer | user decision (2026-12-15): reusable UI goes in the toolkit; no private library unless truly justified |
| 2026-12-15 | R43, R44, Scope, Assumptions | Text Editor's code is unchanged: R43 says so, and R44 drops text-editor R18's `Now:` line | user decision (2026-12-15): a later run moves Text Editor, and no run changes its file dialog meanwhile |
| 2026-12-15 | R51, Toolkit API, Alerts, Definitions | The toolkit gains `Dialog`, `PromptDialog` and `MessageDialog`, as the shared-file-parts brief names them; Spreadsheet's alerts are these, looking and answering as before | user decision (2026-12-15) |
| 2026-12-15 | R52, R23, R26, R27, Menus, Toolkit API, Assumptions | The toolkit gains a document layer modeled on AppKit's (`Document`, `DocumentController`, `DocumentFiles`), holding the document flow, the `File` and `Edit` menus and safe reading and saving; Spreadsheet's documents and Edit menu go through it, their behavior unchanged; no toolkit undo stack yet | user decision (2026-12-15); ADR 0022 |
| 2026-12-15 | R53, R25, Toolkit API, Assumptions | The document layer shows Save and Open windows through `FileChoosers`, a port the app gives; Spreadsheet's compile Files' `browse/` as Text Editor's do, until `org.solibre.file-chooser` | user decision (2026-12-15): the toolkit can't depend on Files |
| 2026-12-15 | R1, R50 | A later documents-only commit rewords gui.md's row 9 and gives the Layers table's Toolkit row the toolkit's wider job | R1's row 9 named the dropped library's pieces; ADR 0021 |
| 2026-12-17 | Toolkit API (`FileChoosers`) | `Now: toolkit-parts` note: one answer per chooser, optional, after the window has gone | toolkit-parts R41 (build batch 5, entry 5.9) |
| 2026-12-17 | Toolkit API (`Dialog`, `PromptDialog`, `MessageDialog`) | `Now: toolkit-parts` notes: button roles, typed answers, optional owners sent to the display, Enter and Escape by role | toolkit-parts R12, R37 to R40 (build batch 5, entry 5.8) |
| 2026-12-15 | Toolkit API (`Dialog`, `MessageDialog`) | `Show` gives `std::expected<std::reference_wrapper<…>, Error>`, `owner` a `Window *` (null for the app); `kNotConnected`, `kOutOfRange` or the display's refusal show nothing and call no handler; answers come in a later turn than `Show`; Enter, not Return, presses the default; `MessageDialog`'s button is 1 to 64 bytes | spec-reviewer 1, 2, 3, project-docs-reviewer 1 (spec-11), architecture-reviewer 2 (design-7) |
| 2026-12-15 | Toolkit API (`Document`, `DocumentFiles`, `FileChoosers`) | `ReadFailure`'s kinds named; `Document::Show` gives its `Window`; a chooser's close comes in the turn after `Close()`, its other answers when they happen | spec-reviewer 4, 5 (spec-11) |
| 2026-12-15 | Toolkit API (`DocumentController`) | `FocusedDocument()` is not public: no app calls it | architecture-reviewer 3 (design-7): add to a public interface only for a real caller |
| 2026-12-15 | Document window | The area below the bar is a stretching `Column`, not a `Box`: a `Box` needs the grid's size given, and the window resizes; the grid grows to fill, and the edit field is 0 high until the worker places it | batch 5 build (`sheet_window`): a `Box` couldn't size the grid |
| 2026-12-15 | Toolkit API (`Document`, `Application`, `Grid`), R33, R49, R3, Reference cases | `Document::Saved()` and `Application::Quit` closing every window listed; refused cells never resent at once; `Grid::OnHeld` added so a window's first cell sets are told from later ones; a run of minus signs has no bound; the `grid` case is 400 × 240 with an error and no `###`, and the `sheet window` case says what it holds | rebuild-1 review: spec-reviewer 3, 2, 5, 4, 6; bug-reviewer 3 |
| 2026-12-15 | Scope, R1, App interface, Q2 | Rebased on the files-app task, which took `app` and `worker` version 6, message ids 61 to 64 and row 9: the `app` interface is version 7 with the grid's messages numbered from 65, the `worker` interface stays at version 6 unchanged, `spreadsheet` is row 10 and `terminal` row 11, and the decision records are numbered 0018 to 0022 | rebase on master (files-app) |
| 2026-12-17 | R23, R27, R49, Toolkit API, Assumptions | `Now: toolkit-parts` lines: the steps on the document's stack holding their changes, Edited as the stack's clean mark, and the toolkit's `Document` with a stack in place of `SetEdited` and `UndoChanged` | toolkit-parts R53, R54 (build batch 4) |
| 2026-12-17 | R51, R53, Menus | `Now: toolkit-parts` lines: the dialogs' button roles, the Save and Open windows as Files' shared `FolderChooser` (the path bar and the Open window's list keys now show in Spreadsheet's), and the Edit items reading the step's name | toolkit-parts R41, R42, R50, R61 (batch 8) |
| 2026-12-18 | Assumptions, R51 | `Now: toolkit-parts` lines in the Assumptions, and `Replace` as the default of R51 | toolkit-parts R2 (rebuild-1 project-docs-reviewer) |
| 2026-12-22 | R25, R53 | A `Now: file-libraries R5, R6, R9` line: the Save and Open windows are the file-chooser library's; Files' `browse/` is gone. | file-libraries R5, R6, R9, build batch 4. |
| 2026-12-22 | R46 | A `Now: toolkit-showcase R45` line: a focused field's border is the orange `focus` token; the `sheet-window` reference is retaken | toolkit-showcase R45 (build batch 1, entry 1.4) |
| 2026-12-24 | Toolkit API | A `Now: adoption R11, R12` line: the document layer is format-neutral: `Chunks`, `kUnreadable`, `DocumentOptions::unreadable` and an untitled name of `Untitled` by default | adoption R11, R12, build batch 2, entry 1. |
| 2026-12-24 | Alerts | A `Now: adoption R13` line: Not text is `kUnreadable`, worded by Spreadsheet's options; the text is unchanged | adoption R13, build batch 2, entry 1. |
| 2026-12-24 | R53, Messages | `Now: adoption R1` lines: the Save and Open windows show the pinned folders, and two lines say the service or its config can't be reached | adoption R1, build batch 3, entry 1. |
| 2026-12-24 | Document window | A `Now: adoption R16` line: the address box and formula bar are the toolkit's toolbar with no edge line; `sheet window`, the sheet boxes and four smoke references are retaken | adoption R16, build batch 3, entry 3. |
| 2026-12-25 | Out of scope, Document window | A `Now: toolkit-polish R35, R45` line: a status bar is in scope; one label shows the selected cell's address | toolkit-polish R41 (build batch 4, entry 4.4) |
| 2026-12-25 | R25, R52, R53, Toolkit API (`Document`, `DocumentController`, `DocumentFiles`, `FileChoosers`) | `Now: app-framework R8, R10, R16, R18` lines: the document layer and `FileChoosers` are the app framework's, `main.cc` makes the windows with `MakeFileChoosers`, and Spreadsheet links the toolkit, the undo library and the app framework and no file library; behavior unchanged | app-framework R26, build batch 3, entry 3. |
| 2026-12-28 | R46 | A `Now: file-tracking switch step I2b` line: the toolkit's grid input opens the edit while the formula is typed, so the `sheet-window` reference is retaken, showing the open edit field and the formula in the bar | file-tracking I2b (build batch 6, step I2b) |
| 2026-12-28 | Glossary (Grid event) | A `Now: file-tracking R46` line: the worker keeps no grid events for the app; `grid-event` is gone | file-tracking J (build batch 7a) |
| 2026-12-29 | R19, R20, R22, App interface, Assumptions | `Now: file-tracking R39, R45, R46` lines: the toolkit's grid input edits; the worker draws | file-tracking entry 26 (evidence fix) |
| 2026-12-29 | R52 | A `Now: file-tracking R19 to R27, R33` line: the document layer follows files and keeps the recent documents, so the `File` menu has Open Recent | file-tracking entry 33 |
| 2026-12-29 | R16, R34 | `Now: file-tracking R45, R46` lines: the grid's selection and edit are the toolkit's; the worker draws | file-tracking entry 26 |
| 2026-12-29 | Toolkit API (`Grid`), R34 | A `Now: file-tracking R39, R45, R46` line on the `Grid` row (the worker's moves and pending text are the toolkit's, no event carries a serial); the R34 line moved up from under the Theme heading | rebuild-1 project-docs-reviewer 5, 9 |
| 2026-12-30 | Definitions (Edit field), R19, R20, R21, R34, R46, Toolkit API (`Grid`), Scene nodes, Tree rules, Document window, Limits, Reference cases | `Now: grid-cell-editor` lines: the edit field is the grid's own cell editor, styled as its cell; the formula bar is its linked field (`SetLinkedField`); `OpenEdit` takes an `EditPlace`; the grid has no other child; the window makes no edit field; `sheet window` is retaken | grid-cell-editor R14, build batch 5, entry 5.1 |
| 2026-12-30 | Q3 | A `Now: steadier-speed-checks` line: a single-sample figure is the minimum of five runs after a warm-up, and a figure fails only above its target × 1.10 | steadier-speed-checks R11 |
| 2026-12-31 | R19, R20, R21, R46, Tree rules, Assumptions | `Now: grid-editor-follow-ups` lines: the cell editor grows to its text's width up to the limit edge, a right-aligned cell's pending, open and commit texts follow the fit rule, presses in the grown part are the editor's, and `sheet-window` is retaken at scales 1 and 2 | grid-editor-follow-ups R23 |
| 2026-12-31 | Reference cases | A `Now: grid-editor-follow-ups R22` note on the `sheet window` row: it draws the editor grown past its cell, outlined whole, at scales 1 and 2 | Fix round 1: project-docs-reviewer 2 |
| 2026-12-31 | R13 | A `Now: canvas-slider R22` line: Shift+wheel scrolls the grid across | canvas-slider R33, entry 7.7 |
| 2027-01-01 | Toolkit API (`Dialog`) | A `Now: basic-widgets` note: `InputDialog` and `ProgressDialog` are subclasses with sizes of their own | basic-widgets R46 |
