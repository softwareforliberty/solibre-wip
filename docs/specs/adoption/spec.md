# Spec: adoption

## Summary

Every app on master moves onto the shared parts that steps 1 to 3 of the
shared-file-parts plan built, so no app keeps its own copy of one: the
toolkit's card layout and modifiers, and the pinned folders in every Save
and Open window. The toolkit's document layer becomes format-neutral, so
Image Editor and later apps that don't edit text can use it. Text Editor
gains the toolkit's status bar and Spreadsheet the toolkit's toolbar. Apart
from what this spec names, no app's behavior or look changes. The users are
people using Text Editor, Spreadsheet and the toolkit demo, app authors (through the toolkit's
and file-chooser library's docs), and the next tasks: file tracking and
Image Editor.

## Scope

**In scope:**

- Spreadsheet, Text Editor, the toolkit demo, Files, System Settings, the
  desktop's About window, the file-chooser library and the toolkit's document layer,
  as the requirements say; their tests, smoke references, docs and the
  gate's rules and breaches; `Now:` lines in earlier specs (R17).
- A survey of every app on master (Files, Text Editor, Spreadsheet, System
  Settings, the demo, and the desktop's menu bar, dock, menus and About
  window) against the toolkit, file-chooser, file-operations and config
  libraries. R1 to R10 and R21 are what it found. Brief items checked and found
  already done are under Assumptions.

**Out of scope:**

- File tracking and Open Recent, the file portal and the sandbox.
- The pinned-places follow-ups, icon themes, Files' deferred items and the
  EINTR cleanup: each a task of its own.
- toolkit-showcase's deferred architecture minors.
- Image Editor, which stays paused.
- Streaming documents too big for memory.
- Copies that no toolkit part replaces yet: cutting UTF-8 text at a byte
  limit (Spreadsheet's `sheet_window.cc` `CutAtKilobyte`, the desktop's
  `menu_view.cc` `Cut`) and keysym constants (`kEscape`, `kReturn` in
  Files and the file-chooser library). R19 records them for later.

## Definitions

- **files-app, text-editor, spreadsheet, system-settings, desktop,
  toolkit-parts, toolkit-showcase, pinned-folders, file-libraries:** the
  specs in `docs/specs/<name>/spec.md`. Document, Save and Open windows,
  Pinned folder, Pinned-places service, Toolbar, Status bar and Panel window
  are as the glossary says.
- **Card layout:** the toolkit's `SetCardContent` and `AddButtonRow`
  (toolkit-parts R36): a window's content column padded `card.padding`,
  gap `card.gap`, fill `card.fill`, children stretched, and a button row
  aligned `end`, gap `card.gap`.
- **Pins client:** the pinned-places bundle's adapter
  `file_chooser/pinned_places_store.h`, the second public header of its
  client library (pinned-folders R42), wired as pinned-folders R39 says of
  Text Editor's: watched by the config library's loop watch helper under
  the name `pinned-places`, with no wait at start or exit.
- **Unchanged:** every existing test and smoke reference of the bundle
  passes with its assertions as they are. Only includes, names R4 and R11
  rename, build lines and `Covers:` comments change, and a test's set-up
  (the arguments and fakes it passes) where R1, R2 or R14 need it. Text
  Editor's refusal tests and fuzz harness change only as R21 says.

## Requirements

### Pinned folders in every Save and Open window

- **R1:** Spreadsheet opens a Pins client with lead `spreadsheet: `. Its
  Save and Open windows show the pinned folders when they open, and their
  sidebar follows each change while open, as pinned-folders R39 says of
  Text Editor's. Spreadsheet carries on in both failures, printing the
  lines of [Messages](#messages): with the service unreachable, the
  `cannot reach` line once in its life, keeping the pinned folders in
  memory (pinned-folders R32); and when the loop refuses the watch, the
  `cannot watch` line (config R10).
- **R2:** The demo does as R1 says, with lead `demo: `, for its File
  chooser section's Open and Save windows.
- **R3:** The gate's pinned-places rule (pinned-folders R42) also holds
  Spreadsheet and the demo: each may include
  `file_chooser/pinned_places_store.h` and no other file of the
  pinned-places bundle, only from its `main.cc`. `scripts/breaches/` gains
  two patches the rule refuses: Spreadsheet's `main.cc` including the
  bundle's `sys/engine.h`, and a demo source other than its `main.cc`
  including `file_chooser/pinned_places_store.h`.

### Modifiers

- **R4:** The file-chooser library's `HeldKeys` goes. Its navigation keys
  and Files' key commands take the toolkit's `Modifiers`, and every binding
  of files-app R41 and file-libraries R6 is unchanged. The boundary rules
  let the file-chooser library's pure core and Files' `core/` name
  `<solibre/toolkit/modifiers.h>` and no other toolkit header. A breach
  patch shows each core refused when it names another toolkit header.

### Card layout

Each window below makes its content with the card layout and keeps no copy
of it. Its bundle is unchanged.

- **R5:** The file-chooser library's Save and Open windows: its own
  `SetCardContent` and `AddButtonRow` in `views/chooser_window.cc` go.
- **R6:** Files' Properties window.
- **R7:** System Settings' window.
- **R8:** The demo's Inspector panel window and Options window
  (`pages/windows_page.cc` `FillWindow`).
- **R9:** The desktop's About window (`about_view.cc`), its content still
  centered both ways.
- **R10:** After R5 to R9, no source outside the toolkit sets a window's
  content column's padding to `card.padding` itself.

### A format-neutral document layer

- **R11:** The toolkit's document layer names no text in what any document
  passes through it, as [Document layer names](#document-layer-names)
  says: the chunk type, the read refusal and its alert's option. Its
  doc comments describe content as bytes, not text. `FileBytes`,
  `DocumentFiles` and `IsText` are unchanged.
  Now: app-framework R8: the document layer is the app framework's
  (`solibre::appframework`); this requirement holds of it.
- **R12:** A refused read's alert shows the app's `unreadable` wording after
  the quoted name. With none set, it shows the default of
  [Document layer names](#document-layer-names).
  Now: app-framework R8: `DocumentOptions` is the app framework's.
- **R13:** Text Editor and Spreadsheet each set `unreadable` to
  ` can't be opened because it isn't UTF-8 text.`, so their Not text alerts
  are unchanged (text-editor Alerts). Each is unchanged but for R11's
  names.
- **R21:** Text Editor's read refuses bytes that aren't text with the
  toolkit's `IsText`, and its `core/document_text.cc` keeps no UTF-8 check
  of its own; its core still names no toolkit header. `Decode` takes bytes
  the shell has already checked with `IsText`, and no longer returns
  `NotText`. Which files Text Editor refuses, and its Not text alert, are
  unchanged. The core tests of the refusal (`TestANulIsNotText`,
  `TestBytesThatAreNotUtf8AreNotText`,
  `TestEveryLengthOfUtf8AtItsEdgesIsText`) move, with the same cases, to a
  test of the shell's read naming `Covers: adoption R21` and text-editor
  R22. The fuzz harness `fuzz_document.cc` checks text-editor Q2's claim
  through `IsText` and then `Decode`.
  Now: app-framework R8: `IsText` is
  `solibre::appframework::IsText`, `<solibre/app-framework/document_files.h>`.

### Toolbar and status bar

- **R14:** Text Editor's document window holds its text area, filling the
  rest, above the toolkit's status bar with no edge line, as Files' has.
  The bar's text is `UTF-8 · <ending>`, where `<ending>` is `LF`, `CRLF`
  or `CR`: the document's line ending as text-editor R23 decides it, `LF`
  for an untitled document. It never shows a message.
  Now: toolkit-polish R36, R45: the bar is full-width and small, 22 high, and
  has its edge line, a horizontal separator along its top, in the role
  `separator`, never a focus color; it holds, in order, the caret's `Ln <line>,
  Col <column>`, `<n> lines`, the selection's `<n> selected` while there is
  one, a growing empty label, and `UTF-8 · <ending>` as above.
- **R15:** The text area still takes the focus when the window is shown,
  and the status bar never takes it. Every other text-editor requirement is
  unchanged. Of Text Editor's references, only those that draw a document
  window are retaken: `document window`, and the smoke test's
  `editor-notes`, `editor-typed`, `editor-hung` and `editor-saved`.
- **R16:** Spreadsheet's row of the address box and the formula bar becomes
  the toolkit's toolbar, with no edge line, holding the same two parts in
  the same order. The address box stays 64 wide, and the formula bar grows
  to the rest. R18, R21 and R34 of spreadsheet, and every other
  spreadsheet requirement, are unchanged. Only its references that draw the
  document window are retaken: `sheet window`, the smoke test's
  `sheet-sums`, `sheet-edited`, `sheet-hung` and `sheet-resumed`, and the
  boxes the smoke test clicks, `tests/smoke/references/sheet-boxes.txt`.

### Docs, specs and records

- **R17:** Each of these gains a `Now: adoption Rn` line and a change log
  row: pinned-folders R39 and R41 (R1, R2), R42 (R3); spreadsheet R53 (R1),
  Messages (R1), Alerts (R13), Document window (R16), and Toolkit API's
  `Document` and `DocumentController` rows (R11, R12); text-editor's
  Document window (R14) and Alerts (R13); toolkit-demo's Messages (R2);
  file-libraries R11 (R1), R6 (R4) and R5 (R5); toolkit-showcase R41 (R2);
  system-settings' Settings window (R7); the desktop's About window (R9);
  and each other the design finds.
- **R18:** The docs in each touched bundle's `docs/` describe what changed:
  the toolkit's reference and how-to (R11, R12), Text Editor's and
  Spreadsheet's reference (R1, R13 to R16), the file-chooser library's
  reference, explanation and tutorial (R1 to R5), the pinned-places
  bundle's reference, explanation and how-to (R1 to R3), the demo's (R2)
  and System Settings' reference (R7). The glossary's Document says "content" where it says
  "text" of an untitled window.
- **R19:** The run's final report lists the copies in Out of scope that no
  toolkit part replaces yet, and the git-ignored note
  `.vibes/ideas/toolkit-text-helpers.md` holds them; this task leaves them
  as they are.
- **R22:** A new decision record in `docs/adr/` amends ADR 0022's
  consequence: the layer refuses bytes as unreadable (`kUnreadable`), and
  each app sets the alert's wording (R11 to R13). ADR 0022's Status line
  says `amended by <number>`, as 0020's and 0022's do for 0025; its
  decision text is not edited.
- **R23:** `docs/architecture/gui.md`'s Deferred list no longer names "a
  status bar" among the text-editing items (R14).
- **R20:** The native tests cover R1, R2, R4, R11 to R16 and R21 and name
  `Covers: adoption Rn`. Every other test and smoke reference of every app
  is unchanged, and each reference retaken names its requirement in the
  change log.

## Interfaces

### Document layer names

| Today | Becomes |
| --- | --- |
| `TextChunks` | `Chunks`, the same type: chunks of bytes given to a sink |
| `Refusal::kNotText` | `Refusal::kUnreadable`: the app can't read the bytes |
| `DocumentOptions::not_text` | `DocumentOptions::unreadable`, default ` can't be opened because this app can't read it.` |
| `DocumentOptions::untitled_name` default `Untitled.txt` | default `Untitled`; Text Editor and Spreadsheet keep setting their own |

The old names go: no alias stays.

### Text Editor's document window

640 × 480 units, minimum 320 × 200, resizable; a column, stretching its
children, of the `TextArea`, growing to fill the rest, then a `StatusBar`,
24 high, with no edge line, holding `UTF-8 · LF`, `UTF-8 · CRLF` or
`UTF-8 · CR`.

### Spreadsheet's document window

As spreadsheet's Document window, but its first child is a `Toolbar` (40
high, padding 0 8, gap 8, centered across) of the address box, 64 wide,
and the formula bar, which grows.

### Messages

| Program | Text | Then |
| --- | --- | --- |
| spreadsheet | `spreadsheet: cannot reach the pinned-places service; keeping the pinned folders in memory` | carries on, once in its life (pinned-folders R32) |
| spreadsheet | `spreadsheet: cannot watch the pinned-places config` | carries on (config R10) |
| demo | `demo: cannot reach the pinned-places service; keeping the pinned folders in memory` | carries on, once in its life (pinned-folders R32) |
| demo | `demo: cannot watch the pinned-places config` | carries on (config R10) |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: the 80% gcovr branch floor over the toolkit and the
  file-chooser library, and every C++ test program under AddressSanitizer
  and UndefinedBehaviorSanitizer. Mutation tests run only when the user
  runs `scripts/by-hand/run-mutation-tests.sh`.
- **Q2:** The target build passes before the first review round, and each
  program's `NEEDED` list is unchanged.
- **Q3:** `make smoke-test` passes under console-shell Q1's 420 seconds as
  desktop Q5 changed it. Every reference not named in R15 or R16 is
  unchanged.
- **Q4:** Every new or changed file passes its guide's linters.

## Constraints

- C++23 on musl, Clang 18, no exceptions or RTTI, errors as
  `std::expected`; no third-party library; vendor sources untouched.
- ADRs 0021 (toolkit parts), 0022 (document layer, as R22 amends it), 0029 (configs owned by
  one component) and 0030 (file-chooser library) hold. Reusable parts go in
  the toolkit, never in a private library.
- American spelling; "service", never server or daemon; each bundle's docs
  in its `docs/`.

## Assumptions

- Brief item 1 is already done: the file-chooser library's Save and Open
  windows have Go to Folder (file-libraries R6, `views/chooser_window.cc`,
  `tests/core/test_go_to.cc`). Text Editor's, Spreadsheet's and the demo's
  windows are that library's `FolderChooser`, so they have it already.
- Brief item 3 is already met, and Text Editor's include of
  `file_chooser/pinned_places_store.h` stays as it is: that header is
  the pinned-places client library's declared public header
  (pinned-folders R42's `Now:` line). The gate's `pinned_places_denied`
  rule, with its breach `pinned-places-chooser-include.patch`, refuses any
  other header of that bundle from Files and Text Editor.
- The survey found that list keys and type-ahead, dialogs, panel windows, the
  search field, the sidebar list, the breadcrumb bar, the stock icons and
  `Ignore` are each used from the toolkit by every app, with no copy left.
  The desktop's bar, dock and menus have nothing to adopt: they use
  `Separator`, `IconTile` and `PopUpMenu`.
- `card.fill` and the window background are the same color in both
  variants (`panel` and `win-bg` in `themes/solibre.kdl`), so the card
  layout's fill changes no pixel in R6 to R9.
- R14 shows no `Saved` message because a timed message would make the
  smoke test's `editor-saved` frame depend on timing.
- The default `unreadable` wording is shown by no app on master. It is a
  detail, and an app such as Image Editor sets its own.
- No other run changes these apps now: the old `vibe/text-area` and
  `vibe/paint-app` states, which still say "running", were set aside before
  toolkit-parts, and Image Editor is paused until this task is done.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-24 | R21 | The failed-decode core test goes with `NotText`, and the case of `TestControlsOtherThanNulAreText` (controls other than NUL are text) is checked through the shell's read with the three moved tests | Review round 1: the shell's read lost that acceptance case. |
| 2026-12-24 | R15, R20 | Retaken for Text Editor's status bar, each read by eye: the render reference `document window` and the smoke references `editor-notes`, `editor-typed`, `editor-hung`, `editor-saved` | R14: each draws a document window, which now ends in the `UTF-8 · LF` bar; build batch 2, entry 3 and batch 3. |
| 2026-12-24 | R16, R20 | Retaken for Spreadsheet's toolbar, each read by eye: the render reference `sheet window`, `tests/smoke/references/sheet-boxes.txt` and the smoke references `sheet-sums`, `sheet-edited`, `sheet-hung`, `sheet-resumed` | R16: the toolbar is 40 high with padding 0 8, so the grid moves up 24 units at scale 2 and the formula bar is 12 units shorter; build batch 3, entry 3. |
| 2026-12-25 | R14 | A `Now: toolkit-polish R36, R45` line: the bar has its edge line, is full-width and small, and holds the caret's line and column, the line count and the selection's length before the encoding and ending | toolkit-polish R41 (build batch 4, entry 4.4) |
| 2026-12-25 | R11, R12, R21 | `Now: app-framework R8` lines: the document layer, `DocumentOptions` and `IsText` are the app framework's; the requirements hold of them unchanged | app-framework R26, build batch 3, entry 3. |
