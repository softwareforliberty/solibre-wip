# Spec: app-framework

## Summary

Documents and the undo stack move out of the toolkit, which keeps widgets,
windows, menus, the event loop and undo's UI hooks. A new public undo
library, `org.solibre.undo`, holds the undo stack with no UI, as
Foundation's `NSUndoManager` sits below AppKit; the toolkit is built over
it. The memory port leaves the toolkit for a header-only public library,
`org.solibre.memory`, under both. A new public app framework, `org.solibre.app-framework`, holds the
document layer, the Save and Open port and the one call that shows the
Save and Open windows, composing the toolkit, the undo library, the
file-chooser library and the file-operations library. The file-chooser
and file-operations libraries become public, so an app may also wire the
Save and Open windows itself. No app's behavior or look changes. The users are
app authors, ours and third parties', through the libraries' headers and
docs, and the next tasks: file tracking, the file portal and Image Editor.

## Scope

**In scope:**

- The toolkit, the three new libraries, the file-chooser and file-operations
  libraries, Text Editor, Spreadsheet, Files and the demo, as the
  requirements say; their tests, references, docs, manifests, export lists
  and the gate's rules and breaches.
- Decision records, `docs/architecture/gui.md`, `docs/README.md`, the
  Layout section of `README.md` (R24), `Now:`
  lines in earlier specs, and the git-ignored briefs of file tracking and
  the file portal (R27).

**Out of scope:**

- File tracking and Open Recent, the file portal, the sandbox, window
  restoration and session restore.
- New document or undo features, or any change in what an app does.
- Image Editor, which stays paused.
- The items of `toolkit-text-helpers.md`, `pinned-folders-later.md`,
  `icon-themes-later.md`, `files-app-deferred.md` and `eintr-cleanup.md`.
- The toolkit's own export list, which keeps its form (Assumptions).

## Definitions

- **toolkit-parts, spreadsheet, text-editor, file-libraries,
  pinned-folders, adoption, toolkit-showcase, console-shell:** the specs in `docs/specs/<name>/spec.md`.
  Undo stack, Undo step, Typing step, Document, Save and Open windows,
  Memory port, Public library and Private library are as the glossary
  says, and so are the new App framework, Undo library and Memory
  library.
- **Document layer:** the toolkit's document parts on master dbc99986:
  `Document`, `DocumentController`, `DocumentOptions`,
  `ShowDocumentWindow`, `DocumentFiles`, `SystemDocumentFiles`,
  `FileBytes`, `FreeBytes`, `Chunks`, `ChunkSink` and `IsText`, with their
  `core/document_*`, `api/document*`, `sys/system_document_files*` and
  `sys/system_file_calls.h`, and the types of `types.h` only they use
  (`FileId`, `ReadFailure`, `Refusal`).
- **Save and Open port:** `FileChoosers`, `FileChooser`, `ChooserAnswers`
  and `SaveTarget`, the toolkit's `file_chooser.h` on master.
- **Entry header:** a header of a library's `include/solibre/<id>/`, the
  only headers other bundles may name.
- **Unchanged:** every existing test and every render and smoke reference
  passes with its assertions and pixels as they are. Only includes,
  namespaces, build lines, a test's set-up (the arguments and fakes it
  passes, where R10 or R16 need it; the stack it builds and the turns it
  ends, where R3, R4 and R6 need it, such as `test_undo_stack` and
  `test_typing_steps` building an undo library stack and ending its
  turns) and the file a test lives in change.
  No reference is retaken.

## Requirements

### The undo library

- **R1:** A library bundle `org.solibre.undo`, its source in
  `src/libraries/org.solibre.undo/`, installs `libsolibre-undo.so.0` in
  the edition as [Libraries](#libraries) says, with its manifest
  `library visibility="public"`.
- **R2:** It holds the undo stack: registering a named or unnamed
  reversal with an optional merge id, groups, pausing, the limit, Undo,
  Redo, `RemoveAll`, the clean mark, `CanUndo`, `CanRedo`, the step names,
  `OnChanged` and `OnAsked`, each behaving as toolkit-parts R43 to R49
  say, unchanged. The toolkit's `core/undo_steps*` and the stack's core
  move into it, with their tests (`test_undo_steps`,
  `test_undo_steps_drops` and the cases of `test_undo_stack` that need no
  window or menu), unchanged.
- **R3:** A stack is made with no application, taking its memory through
  the memory library's port as today (R49), and gives the stack's own
  error, `solibre::undo::Error`, with the two values it gives today,
  `kOutOfRange` and `kNoMemory`, where it gave the toolkit's `Error`. The
  undo library names no header but the C++ runtime's, its own and the
  memory library's entry header, and links nothing but the C++ runtime.
- **R4:** The stack knows no event loop: its owner tells it each turn's
  end. What toolkit-parts R44 and R47 say of one event-loop turn holds of
  the time between two such calls: its registrations make one step, groups
  still open at its end close, and `OnChanged` runs once at its end when
  can-undo, can-redo, either name or clean changed.
- **R5:** The stack offers the toolkit what its Typing steps need
  (toolkit-parts R44, R51): a step of its own, never grouped and not
  paused, placed above an open group's step when the group closes, and
  word of each step an app registers outside Undo and Redo, so the toolkit
  can send its fields `text-break`. An app that links only the undo
  library can ignore both.
  Now: file-tracking R39 to R41: the toolkit holds the Typing steps itself,
  so they are no longer stand-ins for the worker's steps.

### The toolkit's undo hooks

- **R6:** The toolkit links the undo library and keeps
  `Window::UndoStack` and `Application::UndoStack`, now giving the undo
  library's stack, the ready-made Undo and Redo items (toolkit-parts R50),
  fields and text areas joining a window's stack (R51) and the order kept
  while the app is busy (R52). It ends a turn (R4) at the end of each
  event-loop turn for every stack it made and every stack given to it, so
  a stack the app or the app framework uses with the toolkit groups by
  turn as today and the app ends no turn itself. Toolkit-parts R50 to
  R52 and R55 to R57 behave unchanged; `test_undo_fields`,
  `test_undo_items` and the window and menu cases of `test_undo_stack`
  stay in the toolkit, unchanged but for one case: a window lets go of
  the stack it uses when it closes (before its close watchers run) and
  again at its destruction, and a document's stack goes after its
  window's use of it, so the case of a window outliving a destroyed
  shared stack now has the window close first. The ready-made items are
  added by `toolkit::AddUndoItems` ([Moved headers](#moved-headers)). The
  toolkit shows the active stack's state (the Undo and Redo items'
  titles and enabled state) after every linked stack's turn has ended, so
  a handler that closes the focused window leaves nothing read that was
  freed with it; `TestAHandlerThatClosesTheFocusedWindowEndsTheTurnSafely`
  checks it.
- **R32:** `toolkit::Window` gains `OnClosed`, taking a handler the
  toolkit runs once when the window closes, whether by `Close`, its close
  button or its destruction, and never again. Each call adds a handler
  and replaces none: all run once, in the order they were added, so an
  app's handler on a document's window leaves the app framework's in
  place, and R28's tests for R32 cover two handlers on one window. The
  app framework's document layer watches its window through it and names
  no private toolkit header.

### The memory library

- **R31:** A header-only library bundle `org.solibre.memory`, its source
  in `src/libraries/org.solibre.memory/`, with its manifest
  `library visibility="public"`, holds the toolkit's memory port
  (`MemoryPort`, `HeapMemory` and the fallible containers of the
  toolkit's `memory.h` on master), behaving unchanged, in the entry header
  of [Moved headers](#moved-headers). It installs no shared object, so no
  program's `NEEDED` list gains it, and it names no header but the C++
  runtime's. The toolkit's `memory.h` goes, with no alias left.

### The app framework

- **R7:** A library bundle `org.solibre.app-framework`, its source in
  `src/libraries/org.solibre.app-framework/`, installs
  `libsolibre-app-framework.so.0` in the edition as
  [Libraries](#libraries) says, with its manifest
  `library visibility="public"`.
- **R8:** The document layer and the Save and Open port move from the
  toolkit into the app framework, with their tests, unchanged in behavior
  and names but for the namespace and include path of
  [Moved headers](#moved-headers). Spreadsheet R52, R53 and text-editor
  R19 to R28, as later specs left them, hold.
- **R9:** Each `Document`'s stack is an undo library stack: its window's
  fields and areas join it, the document is edited exactly while it isn't
  clean, the controller sets the clean mark when the file takes the
  document, and `DocumentOptions::edit_menu` adds the ready-made items
  (toolkit-parts R53, R56), unchanged. A destroyed `DocumentController`
  closes the documents' windows and the Save and Open windows it shows (an
  answer given in one afterwards goes nowhere and is never reported) and
  leaves no handler of its own on the application: a `reopen`, an `open`
  or a `quit` after it makes no window and runs nothing of it.
  `test_documents` checks each case under the address sanitizer.
  Now: file-tracking R33: `Document::Read` also works on an open document,
  `Accepted()` beside `Refused()` tells the controller the window holds what
  `Read` gave, and each stack keeps 100 steps and 250 MiB by default (R47);
  ADR 0038 gives the decision.
- **R10:** The app framework shows the in-process Save and Open windows
  in one call: it makes the `FileChoosers` a `DocumentController` takes,
  given only the app's `Application` and its pinned folders (a
  file-chooser `PinStore`, or none for no pinned folders). Its windows are
  the file-chooser library's `FolderChooser` (R30), adapted to the port,
  over the system's folders below the home folder, behaving as
  file-libraries R5, pinned-folders R39 and text-editor's Save and Open
  windows say, unchanged. The file portal will later answer the same port,
  the app's code unchanged. The call needs no file-chooser or
  file-operations type from the app but the `PinStore`: the app names no
  file-operations header and links neither library to use it. A second
  form of the call also takes a file-operations `FolderSource` and a home
  folder, and shows the folders below that home as that source reads
  them; tests use it to drive the windows over fakes. It is the convenient
  path, not the only one (R29).
- **R11:** Removed: the file-operations library is public (R19), so the
  app framework's entry headers may name its types; R10 keeps apps from
  having to wire them.
- **R12:** The toolkit holds nothing of R8: its `document.h`,
  `document_files.h`, `file_chooser.h` and `undo_stack.h` and their
  sources go, with no alias or forwarding header left, and `toolkit.h`
  names none of them. The toolkit names no header of the app framework,
  and of the undo and memory libraries only their entry headers.

### The file-chooser library

- **R13:** The file-chooser library's manifest becomes
  `library visibility="public"`, with no linkers, and its export list
  gains a version node as [Libraries](#libraries) says.
- **R14:** The file-chooser library names no header of the app framework
  and doesn't link it, so an app that links only the toolkit, the
  file-chooser library and the file-operations library can show its Save
  and Open windows, as its tutorial shows.
- **R30:** The file-chooser library's `FolderChooser` no longer implements
  the Save and Open port. It keeps its constructor, but for taking its
  pinned folders as an optional reference in place of a nullable pointer
  (ADR 0023), and its `Make` takes a
  `filechooser::ChooserAnswers` and gives a `filechooser::FileChooser`;
  these and `filechooser::SaveTarget` have the members and behavior the
  port's `ChooserAnswers`, `FileChooser` and `SaveTarget` have on master,
  in the file-chooser entry headers of [File chooser
  types](#file-chooser-types). R10's call adapts them to the app
  framework's port.
- **R15:** The toolkit's `file_icons` stays in the toolkit with its stock
  icons, unchanged.

### Apps

- **R16:** Text Editor and Spreadsheet reach documents through the app
  framework's entry headers and make their Save and Open windows with
  R10's call. Outside their tests, neither names a header of the
  file-operations library or the file-chooser library's
  `folder_chooser.h`, and neither program links the file-operations
  library; their tests reach the windows through R10's second form, over
  the file-operations fakes they pass today.
- **R17:** The demo's File chooser section makes its Open and Save windows
  with the file-chooser and file-operations libraries directly, as R29
  allows, through R30's types, and names no app framework header. Its
  behavior page names the undo library's entry header for `Count`'s step.
- **R18:** Files names the undo library's entry header for its app stack
  and links the toolkit, the undo library, the file-chooser and
  file-operations libraries, and not the app framework.
- **R19:** The file-operations library's manifest becomes
  `library visibility="public"`, with no linkers, and its export list
  gains a version node as [Libraries](#libraries) says. Its entry headers
  are a stable ABI from this task on (ADR 0016), each reviewed in the
  design as Constraints say.
- **R29:** An app may make its Save and Open windows without the app
  framework, naming the file-chooser and file-operations libraries' entry
  headers and linking both, as the demo does (R17). The gate refuses no such app,
  and both libraries' tutorials show this path beside R10's call.
- **R20:** Every test and reference of Text Editor, Spreadsheet, Files,
  the demo, the toolkit and the file-chooser library is Unchanged.

### Gate rules

- **R21:** The gate refuses each of these, and `scripts/breaches/` holds a
  patch it refuses for each: an undo or memory library source naming a
  toolkit header; a toolkit source naming an app framework header; a source
  outside the undo library naming one of its headers other than its entry
  headers; a source outside the app framework naming one of its headers
  other than its entry headers; and a file-chooser library source naming
  an app framework header. The existing rules that name
  `<solibre/toolkit/memory.h>` name `<solibre/memory/memory.h>` instead:
  the memory library's entry header names standard headers alone, with
  `scripts/breaches/toolkit-public-include-memory.patch` replaced by a
  patch against it, and Spreadsheet's `core/` names standard headers, its
  own and `<solibre/memory/memory.h>` alone, no toolkit header.

### Docs, specs and records

- **R22:** A new decision record supersedes ADR 0022 and ADR 0025: the
  document layer is the app framework's, not the toolkit's, and undo is a
  library of its own under the toolkit, as `NSUndoManager` is Foundation's,
  with the toolkit keeping its UI hooks; what still holds of them, such as
  text history staying in the worker and the stack's model, is restated.
  The Status lines of 0022 and 0025 say `superseded by <number>`; their
  decision text is not edited.
- **R23:** A new decision record amends ADR 0021, to widgets and UI parts
  apps share (non-UI parts they share go in the app framework or a library
  of their own), and ADR 0030: the file-chooser and file-operations
  libraries are public, and an app reaches the windows through the app
  framework's call (R10) or the libraries themselves (R29). It restates
  ADR 0030's portal reason as holding for the port path: a sandboxed app
  on R10's port sees only the file the user chose, and the portal can
  answer in the windows' place with the app unchanged. An app on the
  direct path lists folders in its own process, so it reads only what its
  sandbox lets it, and the portal doesn't serve it. Their Status
  lines say `amended by <number>`. When another record says the
  file-operations library is private, the design names it and the new
  record amends it likewise. R22's
  and R23's records may be one. A new record amends ADR 0026: the memory
  port is the memory library's (R31), and its Status line says
  `amended by <number>`.
- **R24:** The memory library, the undo library and the app framework
  each have the five docs and a Doxyfile in their `docs/`. The toolkit's
  docs no longer describe the document layer, the undo stack's core or
  the memory port and point to the new
  libraries; the file-operations library's describe it as public, for apps
  as R29 says; the file-chooser library's describe it as public, with no
  `FileChoosers`, R30's types, and R14's and R29's use; Text Editor's, Spreadsheet's, Files' and the demo's docs
  name the parts where they now live. `docs/README.md` indexes the three
  new libraries' docs and each new record. `README.md`'s Layout section
  names the three new libraries and shows the file-chooser and
  file-operations libraries as public.
- **R25:** `docs/architecture/gui.md`'s Layers table: the Toolkit row no
  longer names the document layer, the undo stack or the memory port, but
  the undo hooks; new rows give the Memory library, the Undo library and
  the App framework; the File chooser
  row says it and the file-operations library are public, and the windows
  are reached through the app framework's call or directly (R29).
- **R26:** Each of these gains a `Now: app-framework Rn` line and a change
  log row: toolkit-parts R41, R43 to R53, R55, R57, R58, R60, R61 and
  Toolkit API's `Application`,
  `Window` and `UndoStack` rows; spreadsheet R52, R53 and Toolkit API's
  `Document`, `DocumentController` and `FileChoosers` rows; text-editor's
  Toolkit API and Save and Open windows sections, where their existing
  `Now:` lines name the toolkit's document layer and `FileChoosers`;
  file-libraries R5, R14 and R25; toolkit-showcase R41; adoption R11, R12
  and R21; toolkit-demo R3, as the toolkit now links the undo library;
  console-shell's Edition layout, for each new library's entries
  ([Libraries](#libraries)); and each other the design finds.
- **R27:** The git-ignored `.vibes/ideas/file-tracking-vibe.md` and
  `file-portal-vibe.md` say the watcher goes in the file-operations
  library and the app framework uses it, and that the portal answers the
  app framework's Save and Open port.
- **R28:** The native tests cover R2 to R6, R9, R10, R14, R16 to R19,
  R29 to R32 and name `Covers: app-framework Rn`. Moved tests keep their `Covers:`
  lines.

## Interfaces

### Libraries

| Bundle | File | Entry headers | Namespace | Links | Export list's version node |
| --- | --- | --- | --- | --- | --- |
| `org.solibre.memory` | none: header-only (R31) | `include/solibre/memory/` | `solibre::memory` | nothing | none: nothing to export |
| `org.solibre.undo` | `libsolibre-undo.so.0` | `include/solibre/undo/` | `solibre::undo` | the C++ runtime (R3) | `SOLIBRE_UNDO_0` |
| `org.solibre.app-framework` | `libsolibre-app-framework.so.0` | `include/solibre/app-framework/` | `solibre::appframework` | toolkit, undo, file-chooser, file-operations, the C++ runtime | `SOLIBRE_APP_FRAMEWORK_0` |
| `org.solibre.file-chooser` | unchanged | unchanged | unchanged | toolkit, file-operations, the C++ runtime | `SOLIBRE_FILE_CHOOSER_0` |
| `org.solibre.file-operations` | unchanged | unchanged | unchanged | unchanged | `SOLIBRE_FILE_OPERATIONS_0` |

Each export list exports its namespace's public names and nothing else, as
the toolkit's and file-chooser's do. Each library is in the edition image,
installed as every library bundle is, the memory library with its
manifest alone: each of the three new libraries gains a
`libraries/<bundle>` line in `config/kind-map.txt` (ADR 0015) and its
entries in console-shell's Edition layout (R26).

### File chooser types

| Type | Namespace | Entry header |
| --- | --- | --- |
| `FolderChooser` | `solibre::filechooser` | `<solibre/file-chooser/folder_chooser.h>` |
| `ChooserAnswers`, `FileChooser`, `SaveTarget` | `solibre::filechooser` | `<solibre/file-chooser/chooser.h>` (new) |

### Moved headers

| On master | Becomes |
| --- | --- |
| `<solibre/toolkit/undo_stack.h>`, `solibre::toolkit::UndoStack`, `UndoResult` | `<solibre/undo/undo_stack.h>`, `solibre::undo::UndoStack`, `UndoResult` |
| `UndoStack::AddMenuItems(Application &, Menu &)` | `solibre::toolkit::AddUndoItems(Application &, Menu &)` in `<solibre/toolkit/undo_items.h>`, which `toolkit.h` names (R6) |
| the toolkit's `Error` as `UndoStack`'s, `Document::Undo`'s and `Redo`'s error | `solibre::undo::Error { kOutOfRange, kNoMemory }` in `<solibre/undo/error.h>` (R3); the toolkit's `Error` stays, unchanged, for the rest of the toolkit |
| (new) | `UndoStack::EndTurn` (R4) and `<solibre/undo/stand_ins.h>`'s `StandIns` (R5), as the design names them |
| (new) | `solibre::toolkit::Window::OnClosed` (R32) |
| `<solibre/toolkit/document.h>` | `<solibre/app-framework/document.h>`, in `solibre::appframework` |
| `<solibre/toolkit/document_files.h>` | `<solibre/app-framework/document_files.h>`, in `solibre::appframework` |
| `<solibre/toolkit/file_chooser.h>` | `<solibre/app-framework/file_chooser.h>`, in `solibre::appframework` |
| `FileId`, `ReadFailure`, `Refusal` in `<solibre/toolkit/types.h>` | in an app framework entry header |
| `<solibre/toolkit/memory.h>`, `solibre::toolkit::MemoryPort`, `HeapMemory` and its containers | `<solibre/memory/memory.h>`, in `solibre::memory` (R31), no alias left in the toolkit |
| (new) | R10's call and its second form, `MakeFileChoosers`, in `<solibre/app-framework/save_and_open.h>` |

Type and member names stay as they are. Each program's `NEEDED` list
changes only by gaining the undo library or the app framework where it
calls into it, and Text Editor and Spreadsheet losing the
file-operations library (and the file-chooser library where they no
longer call it); the demo keeps both.

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: the 80% gcovr branch floor counts the undo library and
  the app framework as it counted their code in the toolkit, and every C++
  test program runs under AddressSanitizer and
  UndefinedBehaviorSanitizer. Mutation tests run only when the user runs
  `scripts/by-hand/run-mutation-tests.sh`.
- **Q2:** The target build passes before the first review round.
- **Q3:** `make smoke-test` passes under console-shell Q1's 420 seconds as
  desktop Q5 changed it, every reference unchanged.
- **Q4:** Every new or changed file passes its guide's linters.

## Constraints

- C++23 on musl, Clang 18, no exceptions or RTTI, errors as
  `std::expected`; no third-party library; vendor sources untouched.
- ADR 0016 (visibility in the manifest; public means a stable ABI), 0029
  and 0033 hold; 0021, 0022, 0025, 0026 and 0030 as R22 and R23 change
  them.
- The memory port (ADR 0026) goes into the header-only memory library
  under the toolkit and the undo library (R31), and the stack's error
  into the undo library (R3), every behavior unchanged (brief, Open at the
  start 1; user, 2026-12-24).
- Each public header's names and shape are reviewed in the design before
  they ship.
- American spelling; "service", never server or daemon; each bundle's docs
  in its `docs/`.

## Assumptions

- The brief's "the toolkit names neither" was written before its Open at
  the start 1 settled option B; under B the toolkit names the undo
  library's entry headers (R12).
- "One call" (brief decision 5) is R10's (user, 2026-12-24): the app
  framework makes the in-process windows, so our apps stop wiring the
  file-chooser and file-operations libraries, though any app may still
  (R29). Each app still opens its pinned-places client and hands its
  `PinStore` in, as today, so no app changes how it reaches the
  pinned-places service.
- The file-operations library is public (user, 2026-12-24), replacing
  brief decision 4: a third-party app using it reads and changes only what
  it could anyway, as the brief says of the file-chooser library.
- Include paths and namespaces follow the existing libraries'
  (`solibre/file-chooser/`, `solibre::filechooser`); file names follow
  `libsolibre-toolkit.so.0`.
- ABI majors stay `0`, and no alias of a moved name stays: the toolkit's
  ABI has changed at major 0 in each earlier task (adoption renamed
  `TextChunks` with no alias), and no third-party app exists yet.
- The new and newly public libraries' export lists gain version nodes, as
  the brief's rules ask; the toolkit's list keeps its form, a change for a
  task of its own.
- `FolderView::OpenField`'s nullable `TextField *`, in the newly public
  `folder_view.h`, stays as it is (R20's Unchanged), a known exception to
  ADR 0023; making it an optional reference is a later task (user,
  2026-12-24).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-24 | R6 | A window lets go of its stack when it closes and at its destruction, so the stack a document owns may go after its window's use of it; `TestAWindowOutlivesTheSharedStackItUsed` becomes `TestAWindowLetsGoOfTheSharedStackItUsedWhenItCloses` | Building batch 2: the stack no longer tells windows it is going, so the design's ownership rule (a window releases before its stack goes) is the only safe order |
| 2026-12-24 | R11, R14, R17, R19, R21, R23 to R25, R28, R29, Libraries, Assumptions | The file-operations library becomes public; R11 and the gate rules guarding it go; apps may wire the windows themselves (R29) | Q1 and R10's reading, user's answers to round 1 |
| 2026-12-24 | R10, R16, R17, R23, R24, R26, R28, R29, R30, Definitions, Libraries, File chooser types, Moved headers | New R30 gives the file-chooser library its own chooser types, which R10 adapts; R10 gains a test form over a `FolderSource` and home; R16 limits to non-test sources; R17 picks the direct path; R23 restates ADR 0030's portal reason; R26 adds earlier specs' `Now:` lines; Libraries adds kind-map and Edition layout entries; Moved headers adds the memory port and `Error` | Review round 1 findings (review/spec-1/responses.md) |
| 2026-12-24 | R3, Constraints, Moved headers | The stack gives its own `undo::Error { kOutOfRange, kNoMemory }`; the toolkit's `Error` stays in the toolkit | User's "yes" to design open question 1 |
| 2026-12-24 | Definitions | Unchanged also allows a test's stack and turn set-up to change where R3, R4 and R6 need it, assertions unchanged | User's "yes" to design open question 2 |
| 2026-12-24 | Summary, Scope, Definitions, R3, R6, R12, R21, R23 to R26, R28, new R31, R32, Libraries, File chooser types, Moved headers, Constraints | Brings the spec in line with the design: the header-only public memory library `org.solibre.memory` (R31) and ADR 0026 amended; new `Window::OnClosed` (R32); `toolkit::AddUndoItems`, `UndoStack::EndTurn`, `StandIns`, `chooser.h` and `save_and_open.h` named; toolkit-demo R3 gains a `Now:` line | Design's choices left open by the spec |
| 2026-12-24 | R21, R32 | R32: each `OnClosed` call adds a handler, all run in order, tested with two; R21: the rules and breach naming the toolkit's `memory.h` move to `<solibre/memory/memory.h>`, Spreadsheet's `core/` naming it and no toolkit header | Review round 3 findings (review/spec-3/responses.md) |
| 2026-12-24 | R30, Scope | R30: `FolderChooser`'s constructor takes its pinned folders as an optional reference, not a nullable pointer, as ADR 0023 asks before the header goes public; Scope adds `README.md`'s source layout section | Design review round 1 (review/design-1/responses.md: project-docs-reviewer 2, 5) |
| 2026-12-24 | Scope, R24, Assumptions | Scope names `README.md`'s Layout section, and R24 says what it shows; `FolderView::OpenField`'s nullable pointer is a known exception to ADR 0023, left for a later task | spec-reviewer 1 (review/spec-5/responses.md); user, 2026-12-24 |
| 2026-12-25 | R6, R9 | The toolkit shows the active stack's state after every linked stack's turn has ended, so a handler that closes the focused window leaves nothing read; the document controller's destruction closes the Save and Open windows it shows (their answers go nowhere) and clears the handlers it set on the application | bug-reviewer 1; resource-leak-reviewer 2 to 4 (review/rebuild-1) |
| 2026-12-25 | R6, R9 | The two sentences the row above names are now in R6 and R9, with tests: a destroyed controller's Save and Open windows, and its handlers | spec-reviewer 1; test-reviewer 1, 2 (review/rebuild-2) |
| 2026-12-26 | R5, R9 | `Now: file-tracking` lines: `Read` on an open document, `Accepted()`, the 100-step and 250 MiB defaults (R33, R47, ADR 0038); Typing steps held by the toolkit (R39 to R41) | file-tracking entry 16 |
