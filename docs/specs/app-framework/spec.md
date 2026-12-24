# Spec: app-framework

## Summary

Documents and the undo stack move out of the toolkit, which keeps widgets,
windows, menus, the event loop and undo's UI hooks. A new public undo
library, `org.solibre.undo`, holds the undo stack with no UI, as
Foundation's `NSUndoManager` sits below AppKit; the toolkit is built over
it. A new public app framework, `org.solibre.app-framework`, holds the
document layer, the Save and Open port and the one call that shows the
Save and Open windows, composing the toolkit, the undo library, the
file-chooser library and the file-operations library. The file-chooser
and file-operations libraries become public, so an app may also wire the
Save and Open windows itself. No app's behavior or look changes. The users are
app authors, ours and third parties', through the libraries' headers and
docs, and the next tasks: file tracking, the file portal and Image Editor.

## Scope

**In scope:**

- The toolkit, the two new libraries, the file-chooser and file-operations
  libraries, Text Editor, Spreadsheet, Files and the demo, as the
  requirements say; their tests, references, docs, manifests, export lists
  and the gate's rules and breaches.
- Decision records, `docs/architecture/gui.md`, `docs/README.md`, `Now:`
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
  says, and so are the new App framework and Undo library.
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
  passes, where R10 or R16 need it) and the file a test lives in change.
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
  a memory port as today (R49). The undo library names no header but the
  C++ runtime's and its own, and links nothing but the C++ runtime, save a
  base library the design may put under both it and the toolkit for the
  memory port and the error type (Constraints).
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
  stay in the toolkit, unchanged.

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
  (toolkit-parts R53, R56), unchanged.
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
  and of the undo library only its entry headers.

### The file-chooser library

- **R13:** The file-chooser library's manifest becomes
  `library visibility="public"`, with no linkers, and its export list
  gains a version node as [Libraries](#libraries) says.
- **R14:** The file-chooser library names no header of the app framework
  and doesn't link it, so an app that links only the toolkit, the
  file-chooser library and the file-operations library can show its Save
  and Open windows, as its tutorial shows.
- **R30:** The file-chooser library's `FolderChooser` no longer implements
  the Save and Open port. It keeps its constructor, and its `Make` takes a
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
  patch it refuses for each: an undo library source naming a toolkit
  header; a toolkit source naming an app framework header; a source
  outside the undo library naming one of its headers other than its entry
  headers; a source outside the app framework naming one of its headers
  other than its entry headers; and a file-chooser library source naming
  an app framework header.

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
  and R23's records may be one. When the design moves the memory port or
  the error type, its record amends or supersedes ADR 0026 likewise.
- **R24:** The undo library and the app framework each have the five docs
  and a Doxyfile in their `docs/`. The toolkit's docs no longer describe
  the document layer or the undo stack's core and point to the new
  libraries; the file-operations library's describe it as public, for apps
  as R29 says; the file-chooser library's describe it as public, with no
  `FileChoosers`, R30's types, and R14's and R29's use; Text Editor's, Spreadsheet's, Files' and the demo's docs
  name the parts where they now live. `docs/README.md` indexes both new
  libraries' docs and each new record.
- **R25:** `docs/architecture/gui.md`'s Layers table: the Toolkit row no
  longer names the document layer or the undo stack, but the undo hooks;
  new rows give the Undo library and the App framework; the File chooser
  row says it and the file-operations library are public, and the windows
  are reached through the app framework's call or directly (R29).
- **R26:** Each of these gains a `Now: app-framework Rn` line and a change
  log row: toolkit-parts R41, R43 to R53, R55, R57, R58 (when the design
  moves the memory port), R60, R61 and Toolkit API's `Application`,
  `Window` and `UndoStack` rows; spreadsheet R52, R53 and Toolkit API's
  `Document`, `DocumentController` and `FileChoosers` rows; text-editor's
  Toolkit API and Save and Open windows sections, where their existing
  `Now:` lines name the toolkit's document layer and `FileChoosers`;
  file-libraries R5, R14 and R25; toolkit-showcase R41; adoption R11, R12
  and R21; console-shell's Edition layout, for each new library's entries
  ([Libraries](#libraries)); and each other the design finds.
- **R27:** The git-ignored `.vibes/ideas/file-tracking-vibe.md` and
  `file-portal-vibe.md` say the watcher goes in the file-operations
  library and the app framework uses it, and that the portal answers the
  app framework's Save and Open port.
- **R28:** The native tests cover R2 to R6, R9, R10, R14, R16 to R19,
  R29 and R30 and name `Covers: app-framework Rn`. Moved tests keep their `Covers:`
  lines.

## Interfaces

### Libraries

| Bundle | File | Entry headers | Namespace | Links | Export list's version node |
| --- | --- | --- | --- | --- | --- |
| `org.solibre.undo` | `libsolibre-undo.so.0` | `include/solibre/undo/` | `solibre::undo` | the C++ runtime (R3) | `SOLIBRE_UNDO_0` |
| `org.solibre.app-framework` | `libsolibre-app-framework.so.0` | `include/solibre/app-framework/` | `solibre::appframework` | toolkit, undo, file-chooser, file-operations, the C++ runtime | `SOLIBRE_APP_FRAMEWORK_0` |
| `org.solibre.file-chooser` | unchanged | unchanged | unchanged | toolkit, file-operations, the C++ runtime | `SOLIBRE_FILE_CHOOSER_0` |
| `org.solibre.file-operations` | unchanged | unchanged | unchanged | unchanged | `SOLIBRE_FILE_OPERATIONS_0` |

Each export list exports its namespace's public names and nothing else, as
the toolkit's and file-chooser's do. Each library is in the edition image,
installed as every library bundle is: each new library (and the base
library, if the design makes one) gains a `libraries/<bundle>` line in
`config/kind-map.txt` (ADR 0015) and its entries in console-shell's
Edition layout (R26).

### File chooser types

| Type | Namespace | Entry header |
| --- | --- | --- |
| `FolderChooser` | `solibre::filechooser` | `<solibre/file-chooser/folder_chooser.h>` |
| `ChooserAnswers`, `FileChooser`, `SaveTarget` | `solibre::filechooser` | an entry header of the file-chooser library the design names |

### Moved headers

| On master | Becomes |
| --- | --- |
| `<solibre/toolkit/undo_stack.h>`, `solibre::toolkit::UndoStack`, `UndoResult` | `<solibre/undo/undo_stack.h>`, `solibre::undo::UndoStack`, `UndoResult` |
| `UndoStack::AddMenuItems(Application &, Menu &)` | a toolkit call the design names, as R6 says |
| `<solibre/toolkit/document.h>` | `<solibre/app-framework/document.h>`, in `solibre::appframework` |
| `<solibre/toolkit/document_files.h>` | `<solibre/app-framework/document_files.h>`, in `solibre::appframework` |
| `<solibre/toolkit/file_chooser.h>` | `<solibre/app-framework/file_chooser.h>`, in `solibre::appframework` |
| `FileId`, `ReadFailure`, `Refusal` in `<solibre/toolkit/types.h>` | in an app framework entry header |
| `MemoryPort`, `HeapMemory`, `Error` in the toolkit | where the design puts them (Constraints); if moved, no alias left in the toolkit |
| (new) | R10's call and its second form, in an app framework entry header the design names |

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
  and 0033 hold; 0021, 0022, 0025 and 0030 as R22 and R23 change them.
- Where the memory port (ADR 0026) and the toolkit's `Error`, which the
  stack uses today, go is the design's: into the undo library or a small
  base library under both, every behavior unchanged (brief, Open at the
  start 1).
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

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-24 | R11, R14, R17, R19, R21, R23 to R25, R28, R29, Libraries, Assumptions | The file-operations library becomes public; R11 and the gate rules guarding it go; apps may wire the windows themselves (R29) | Q1 and R10's reading, user's answers to round 1 |
| 2026-12-24 | R10, R16, R17, R23, R24, R26, R28, R29, R30, Definitions, Libraries, File chooser types, Moved headers | New R30 gives the file-chooser library its own chooser types, which R10 adapts; R10 gains a test form over a `FolderSource` and home; R16 limits to non-test sources; R17 picks the direct path; R23 restates ADR 0030's portal reason; R26 adds earlier specs' `Now:` lines; Libraries adds kind-map and Edition layout entries; Moved headers adds the memory port and `Error` | Review round 1 findings (review/spec-1/responses.md) |
