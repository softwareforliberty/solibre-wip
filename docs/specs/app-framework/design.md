# Design: app-framework

## Kind of software

- **Libraries** (the libraries guide), for the memory, undo and app
  framework libraries and the newly public file-chooser and
  file-operations libraries: entry headers over hidden internals, a pure
  core, a system edge, shared objects with a versioned export list, as
  the toolkit and the file libraries are.
- **Desktop applications** (the desktop applications guide), for Text
  Editor, Spreadsheet, Files and the demo, whose structure stands: only
  what they name and link changes.
- **Build, test and gate tooling:** the Makefile, test kinds, the gate's
  rules and breaches, the edition image.

`<M>` is `src/libraries/org.solibre.memory`, `<U>` `…/org.solibre.undo`,
`<AF>` `…/org.solibre.app-framework`, `<K>` the toolkit's, `<FC>` the
file-chooser's and `<FO>` the file-operations library's folders; `<TE>`,
`<SS>`, `<F>` and `<D>` are Text Editor's, Spreadsheet's, Files' and the
demo's.

## Approach

**Move, don't rewrite.** Each moved file keeps its code; only its
namespace, include paths and folder change, laid out as the file
libraries are: entry headers in `include/solibre/<name>/`, sources in
`core/` (pure), `sys/` (system edge) and `api/` (the public classes),
private headers beside their sources. A library compiles with
`-I<lib> -I<lib>/include`; every other bundle gets only `-I<lib>/include`.

**Three libraries, not two.** The undo stack takes its memory through the
memory port and may name no toolkit header (R3), so `memory.h` leaves the
toolkit for a header-only public library, `org.solibre.memory`, under the
toolkit and the undo library: no shared object, so no program's `NEEDED`
list grows. See [0036](../../adr/0036-the-memory-port-is-a-header-only-public-library.md).
The toolkit's `Error`, whose 46 values are the scene's rules, stays in the
toolkit; the undo library has an `Error` of its own holding the two values
its stack gives, `kOutOfRange` and `kNoMemory` (R3).

**The undo stack knows no window.** `undo::UndoStack` is today's stack
with no `Application`: its owner calls `EndTurn()` (R4). What the
toolkit's Typing steps need (R5) is a second public class, `StandIns`,
over a stack: keyed steps of their own, dropping them by key, the clean
mark's two Typing rules, and `OnBreak`, which the stack runs where a run
of typing must end. An app ignores it. The toolkit keeps one **stack
link** per stack it uses (a window's, the app's, or one given by
`Window::SetUndoStack`): the link holds the `StandIns` and the Typing
steps, hears the worker's reports and ends the stack's turn at each loop
turn (R6). See [0034](../../adr/0034-documents-are-the-app-frameworks-undo-is-a-library-under-the-toolkit.md).

**The app framework adapts the file chooser.** The file-chooser library's
`FolderChooser` answers its own `filechooser::ChooserAnswers` (R30), so
the library names nothing above it (R14); the app framework's
`MakeFileChoosers` (R10) wraps one in the framework's `FileChoosers`
port, which the file portal will answer later. See
[0035](../../adr/0035-widgets-go-in-the-toolkit-shared-non-ui-parts-in-public-libraries.md).

**The document layer needs one new toolkit call:** it watched its window
close through the toolkit's private `WindowNode::OnClosing`; the toolkit
gains `Window::OnClosed` (R32), so the layer uses public calls only.

Not chosen:

- **The memory port in the undo library** (`undo::FallibleVector` in
  Spreadsheet's sheet and the toolkit's text): a lasting misnomer in a
  stable ABI. **A memory `.so`:** every toolkit program's `NEEDED` grows,
  against Moved headers.
- **The toolkit's `Error` moved down whole:** scene limits in a library
  under the toolkit, and about 150 files' namespaces changed.
- **A toolkit call to adopt a stack** (`Application::Adopt`): Files'
  stack becomes `Application::UndoStack()`, and documents give theirs
  through `SetUndoStack` as now; no caller needs another.
- **`FolderChooser` implementing the app framework's port:** the
  file-chooser library would link the framework above it, and the demo
  (R17) would too.

## Components

All C++ is C++23 without exceptions or RTTI. Each entry header names
standard headers and the entry headers its Boundary rules allow, and
carries its library's export macro; the libraries build with
`-fvisibility=hidden`, their `detail` types hidden.

### Memory library: `<M>`

- **Job:** the memory port for the toolkit, the undo library, the app
  framework and apps (R3, R31).
- **Depends on:** the standard library.
- **Interface:** `include/solibre/memory/memory.h`, namespace
  `solibre::memory`: `MemoryPort`, `HeapMemory()`, `FallibleVector`,
  `FallibleText`, `FallibleArray`, the toolkit's `memory.h` unchanged but
  for its namespace. `manifest.kdl`: `library visibility="public"`; no
  export list (nothing to export); `docs/` (R24).
- **Entry points:** `memory.h`. Test: `tests/test_memory.cc`, the
  toolkit's moved.

### Undo library core: `<U>/core/`

- **Job:** R2's stack: the toolkit's `core/undo_steps.{h,cc}`, moved,
  namespace `solibre::undo::detail`, naming `<solibre/undo/error.h>` and
  `<solibre/memory/memory.h>`.
- **Depends on:** the standard library, the memory library.
- **Entry points:** none; private to `<U>`.

### Undo library: `<U>/api/` and its entry headers

- **Job:** R1 to R5.
- **Depends on:** its core, the memory library, the C++ runtime.
- **Interface,** namespace `solibre::undo`:
  - `export.h`: `SOLIBRE_UNDO_EXPORT`.
  - `error.h`: `enum class Error : std::uint8_t { kOutOfRange, kNoMemory }`,
    each documented as the toolkit's same-named value is.
  - `undo_stack.h`: `UndoResult`; `UndoStack(memory::MemoryPort & =
    memory::HeapMemory())`; every member master's has (`Register` named
    and unnamed with `merge_id`, `BeginGroup`, `EndGroup`, `Pause`,
    `Resume`, `SetLimit`, `Undo`, `Redo`, `RemoveAll`, `SetClean`,
    `IsClean`, `CanUndo`, `CanRedo`, `UndoName`, `RedoName`, `OnChanged`,
    `OnAsked`), giving `undo::Error`, but `AddMenuItems`; and
    `EndTurn()`: closes open groups, joins the turn's registrations as one
    step and runs `OnChanged` once if can-undo, can-redo, a name or clean
    changed since the last (R4); `AskUndo()` and `AskRedo()`: `OnAsked`'s
    handler, else `Undo` or `Redo` with the error dropped, which the
    toolkit's items call (toolkit-parts R50); `StandIns()`: the stack's
    one `StandIns`. Pimpl, as now.
  - `stand_ins.h`: `StepKey{owner, detail}` (two `std::uint64_t`; owner 0
    is never matched); `StandIns`, documented as existing for the
    toolkit's Typing steps: made only by its stack, inside the stack's
    Impl, never copied or moved, so a stack has exactly one and no second
    can be made; `Register(name, F&&, StepKey)`: outside Undo and
    Redo a step of its own, never grouped, not paused, placed above an
    open group's step when it closes; while a reversal runs, the step
    that reverses it, in the room R49 holds (R5); `DropIf(match)`, each
    keyed step whose key `match` accepts, unrun (an inline template over
    an exported erased call, as `Register` is); `MarkDirty()`;
    `LoseClean()`; `OnBreak(std::function<void()>)`, run after each step
    `UndoStack::Register` adds outside Undo and Redo and each
    `RemoveAll` and `SetClean` that succeeds (R5); `Memory()`; `Reset()`:
    drops its keyed steps, unrun, and its `OnBreak`, as the stack's
    destruction does.
  - `undo.map`: `SOLIBRE_UNDO_0`, exporting `solibre::undo::*`.
- **Entry points:** the four headers. Test support:
  `tests/support/undo_fixtures.h` (the toolkit's moved) and `turns.h`
  (`InTurns(stack, steps)`: runs each step, then `EndTurn()`).

### Toolkit undo hooks: `<K>/`

- **Job:** R6, R12, R15, R32.
- **Depends on:** the undo and memory libraries' entry headers.
- **Interface:**
  - Public: `undo_items.h`: `AddUndoItems(Application &, Menu &) ->
    std::expected<void, Error>`, `UndoStack::AddMenuItems` as on master.
    `window.h`: `UndoStack()` and `SetUndoStack(undo::UndoStack &)` over
    a forward-declared `undo::UndoStack`; new `OnClosed(std::function<void()>)`,
    run once however the window closes (`Close`, its close button, its
    destruction); each call adds a handler, all run in the order added. `application.h`: `UndoStack()` gives `undo::UndoStack &`.
    `toolkit.h` names `undo_items.h`, not the four headers R12 removes.
    `types.h` loses `FileId`, `ReadFailure`, `Refusal`; `memory.h`,
    `undo_stack.h`, `document*.h`, `file_chooser.h` go.
  - Private: `api/stack_link.{h,cc}`: `detail::StackLink final :
    StackEvents, TextHistory`, one per stack the toolkit uses, counting its
    users (windows, the app), holding the stack and its `TypingSteps`,
    and calling the stack's `StandIns().Reset()` when it goes;
    `UndoAsked` calls `stack.AskUndo` or `AskRedo`, `UndoText` and `TextBreak` go to the
    worker as `UndoStack::Impl`'s did. `api/undo_registry`: links by
    stack (`Acquire`, `Release`), the app's stack, the items; `EndTurn`
    calls each linked stack's `EndTurn()`, then shows the active one.
    `core/typing_steps`: `TypingSteps(undo::UndoStack &, TextHistory &)`
    over the stack's `StandIns()`; `OnBreak` calls `BreakAll`. `api/undo_stack.cc`
    goes; `core/undo_steps*` move to `<U>`; `file_icons` stays (R15).
- **Entry points:** as now, with `undo_items.h`, less the removed headers.

### App framework core: `<AF>/core/`

- **Job:** R8's pure state.
- **Interface:** the toolkit's `core/document_state*`, `document_titles`,
  `document_save_name`, `display_name`, `alert_texts`, `text_bytes`,
  moved, namespace `solibre::appframework::detail`; `text_bytes.cc` names
  the display's `scene/text_check.h`, whose `.cc` the library compiles in,
  as the toolkit does.
- **Entry points:** none; private.

### App framework edge: `<AF>/sys/`

- **Job:** R8's file reading and saving.
- **Interface:** the toolkit's `sys/system_document_files*`,
  `system_file_calls.h`, moved, with `kit/unique_fd.h` of the service kit.
- **Entry points:** none; private.

### App framework: `<AF>/api/` and its entry headers

- **Job:** R7 to R10.
- **Depends on:** its core and edge, the toolkit's, undo's, memory's,
  file-chooser's and file-operations' entry headers.
- **Interface,** namespace `solibre::appframework`:
  - `export.h`: `SOLIBRE_APP_FRAMEWORK_EXPORT`.
  - `document_files.h`: `FileId`, `ReadFailure`, `Refusal`, `FreeBytes`,
    `FileBytes`, `ChunkSink`, `Chunks`, `DocumentFiles`,
    `SystemDocumentFiles`, `IsText`.
  - `file_chooser.h`: `SaveTarget`, `ChooserAnswers`, `FileChooser`,
    `FileChoosers`.
  - `document.h`: `Document(toolkit::Application &, memory::MemoryPort & =
    memory::HeapMemory())`, `UndoStack()` giving `undo::UndoStack &`,
    `Undo()` and `Redo()` giving `std::expected<void, undo::Error>`, the
    rest as on master; `DocumentOptions`; `ShowDocumentWindow`;
    `DocumentController` (R9: `edit_menu` calls `toolkit::AddUndoItems`;
    the shown window gets the document's stack by `SetUndoStack` and its
    end by `OnClosed`).
  - `save_and_open.h` (R10): `Pins`, an alias of
    `std::optional<std::reference_wrapper<filechooser::PinStore>>` (ADR
    0023); `MakeFileChoosers(toolkit::Application &, Pins pins =
    std::nullopt) -> std::unique_ptr<FileChoosers>`, over a
    `fileoperations::SysFolders` it owns and `HomeFolder()`; and
    `MakeFileChoosers(application, fileoperations::FolderSource &,
    std::string home, Pins pins = std::nullopt)`, over those. The object
    given outlives the controller it is passed to.
  - Private: `api/chooser_bridge.{h,cc}`: the `FileChoosers` that owns a
    `filechooser::FolderChooser` (and, for the first form, the
    `SysFolders`), and per chooser an answers adapter and a `FileChooser`
    forwarding `ShowSave`, `ShowOpen`, `Raise` and `Close`.
  - `app-framework.map`: `SOLIBRE_APP_FRAMEWORK_0`, exporting
    `solibre::appframework::*`.
- **Entry points:** the five headers. Test support: `tests/support/`:
  `documents_rig.h`, `fake_document_files.h`, `state_fixtures.h`, the
  toolkit's moved.

### File-chooser library: `<FC>/`

- **Job:** R13, R14, R30.
- **Interface:** new `chooser.h`: `filechooser::SaveTarget`,
  `ChooserAnswers`, `FileChooser`, the port's members and behavior on
  master. `folder_chooser.h`: `FolderChooser` with no base, its
  constructor as now but for its last parameter,
  `std::optional<std::reference_wrapper<PinStore>> pins = std::nullopt`
  in place of `PinStore *pins = nullptr` (ADR 0023; `chooser_window`
  takes the same), `Make(ChooserAnswers &) -> std::unique_ptr<FileChooser>`;
  `views/chooser_window` answers through these. `manifest.kdl` public,
  no linkers; `file-chooser.map` gains the node `SOLIBRE_FILE_CHOOSER_0`.
  `tests/support/chooser_rig.h` keeps the fakes and icons and makes no
  chooser of the framework's.
- **Entry points:** as now, with `chooser.h`.

### File-operations library: `<FO>/`

- **Job:** R19.
- **Interface:** `manifest.kdl` public, no linkers; `file-operations.map`
  gains `SOLIBRE_FILE_OPERATIONS_0`; `UndoPort`'s comment says Files keeps
  its step in an undo library stack.

### Public headers reviewed

Each ships at ABI major 0 with the names and shapes above or as on
master; their plain structs (`Entry`, `Outcome`, `Row`, …) and ports grow
only at a major (ADR 0016).

| Library | Headers | Review |
| --- | --- | --- |
| Memory | `memory.h` | As the toolkit's: header-only, nothing exported. |
| Undo | `error.h`, `undo_stack.h`, `stand_ins.h`, `export.h` | Pimpl classes, `StandIns` living in its stack's Impl, one per stack; no `bool` direction flag; `StepKey` is two integers that never grow; templates call one exported erased call each. |
| App framework | `document.h`, `document_files.h`, `file_chooser.h`, `save_and_open.h`, `export.h` | As master's toolkit headers but for namespace and `undo::Error`; `save_and_open.h` names `PinStore` and `FolderSource` alone of the file libraries. |
| File-chooser | `chooser.h`, `folder_chooser.h`, `browser.h`, `go_to.h`, `listing.h`, `list_selection.h`, `navigation.h`, `navigation_keys.h`, `path_bar.h`, `pins_port.h`, `sidebar.h`, `folder_view.h` | Ship as they are, but for `chooser.h` and `folder_chooser.h` (R30, its pins an optional reference); `folder_view.h`'s `FolderView::OpenField` keeps its nullable `TextField *` (R20), a known exception to ADR 0023 left for a later task (spec Assumptions); view headers name toolkit types, the platform's own ABI. |
| File-operations | `entry_names.h`, `entry_texts.h`, `failure.h`, `operations.h`, `path_text.h`, `places.h`, `ports.h`, `system.h`, `trash.h` | Ship as they are; `UndoPort`'s comment only. |

### Apps

- **Text Editor and Spreadsheet** (R16): run files and documents name
  `<solibre/app-framework/…>`, `<solibre/undo/…>`, `<solibre/memory/…>`;
  `RunTextEditor` and `RunSpreadsheet` take `appframework::FileChoosers &`
  in place of the `FolderSource`, `PinStore` and home; `main.cc` calls
  `MakeFileChoosers(application, pins)`; their test rigs call the second
  form over `chooser_rig.h`'s fakes. Spreadsheet's core names
  `memory.h`.
- **Files** (R18): `AppUndo` holds `application.UndoStack()`, limit 1
  (toolkit-parts R55), naming `undo_stack.h`; `Ignore` of an undo result
  becomes `std::ignore =` (clang-tidy's `bugprone-unused-return-value`
  refuses a `static_cast<void>` of it, and the toolkit's `Ignore` takes
  toolkit results only). `~AppUndo` takes back the stack's `OnChanged` and
  its step, as the stack outlives it.
- **Demo** (R17): `run_demo` calls `toolkit::AddUndoItems`; the behavior
  page names `undo_stack.h`; the File chooser section answers a
  `filechooser::ChooserAnswers`, and `run_demo` passes its pins to
  `FolderChooser` as `pins`, not `&pins`.
- **Desktop, System Settings, the display's speed tests:** only
  `memory.h`'s path and namespace, where they name it.

### Build: the Makefile

- **Job:** R1, R7, R13, R19, Q1, Q2.
- **Interface:**
  - `MEMORY_*`, `UNDO_*`, `APP_FRAMEWORK_*` bundle ids, source folders,
    `_INCLUDES`; kind map lines; `EDITION_BUNDLES` gains the three.
    `MEMORY_FILES` is `manifest.kdl` alone. `UNDO_*` and
    `APP_FRAMEWORK_*` sections as `FILE_OPERATIONS_*` and
    `FILE_CHOOSER_*`: ABI 0, `_LINKS` per [Libraries](spec.md#libraries),
    stamped link with the version script; the app framework also compiles
    `scene/text_check.cc` and the service kit's `unique_fd`.
  - `TOOLKIT_LINKS` gains undo, its link line `UNDO_FILE`, its flags the
    undo and memory includes. Programs' `_LINKS`: Text Editor and
    Spreadsheet the toolkit, undo and the app framework; Files and the demo the toolkit, undo and
    both file libraries.
  - Native archives `UNDO_NATIVE_LIB` and `APP_FRAMEWORK_NATIVE_LIB`
    (without the scene and kit objects the test kinds compile).
  - Test kinds: `memory`; `undo-core` (`core`), `undo-api` (`core api`);
    `app-framework-core`, `-sys`, and `-api` (over `CXX_ALSO_RENDER`, as
    `file-chooser-render`). Every kind compiling the toolkit's sources
    links undo's archive; `text-editor-render` and `spreadsheet-render`
    the app framework's; `spreadsheet-core` takes `MEMORY_INCLUDES`.
  - `scripts/check`, gate lists, `.clang-tidy`, `gcovr.cfg`, the mutation
    scope and `edition-check-file-libraries-layout.sh` (the new `NEEDED`
    lists) name the three libraries as they name the file libraries.

### Gate: `check-lines.sh`, `check-bundles.sh`

- **Job:** R21, R29, Q4. **Interface:** Boundary rules' rules and breach
  patches.

### Documents

- **Job:** R22 to R27.
- **Interface:** ADRs 0034 to 0036, with 0020, 0021, 0022, 0025, 0026 and
  0030's Status lines (0020's gains "and 0036 (the port and containers are
  the memory library's)"); the three new bundles' `docs/` (five docs,
  `Doxyfile`); the toolkit's, file-chooser's, file-operations' (tutorials
  show R10's call and R29's direct path), the apps' docs; `docs/README.md`;
  `README.md`'s Layout section, naming the memory library, the undo
  library and the app framework, and showing the file-chooser and
  file-operations libraries as public (R24);
  `gui.md`'s Layers (R25, and a Memory library row); R26's `Now:` lines
  with change log rows, plus toolkit-demo R3 (the toolkit links undo),
  `Now: app-framework R16` lines for text-editor R18, spreadsheet R25 and
  file-libraries R9 and R22 (Text Editor and Spreadsheet no longer
  link the file-operations library), and any line the build finds naming
  the toolkit's links; R27's two briefs.

## Boundary types

- **Undo to toolkit:** `StepKey` (window above node) and `UndoResult`; the
  link turns worker reports into `StandIns::Register` and `DropIf`.
- **Port to chooser:** `appframework::SaveTarget` and the answers become
  `filechooser::` ones, field by field, in `chooser_bridge` alone.
- **Errors:** `undo::Error` crosses unconverted: `Document::Undo` gives
  it; the toolkit's `Error` stays for widgets, menus and windows.

## Flows

- **A turn ends** (R4, R6): the loop → `Application::EndTurn` →
  `UndoRegistry::EndTurn(active)` → each linked stack's `EndTurn()`
  (`OnChanged`) → the items show the active stack.
- **Typing** (R5, R51): a worker report → dispatch → the window's link
  `TextStep` → `TypingSteps::OnReport` → `StandIns::Register("Typing",
  …, key)`.
- **An app's own step** (R5): `UndoStack::Register` → `OnBreak` → the
  link → `TypingSteps::BreakAll` → `text-break` to the worker.
- **Edit > Undo** (R6, R9): an item → the active link `UndoAsked` →
  `stack.AskUndo()` → `OnAsked` (the document's virtual `Undo`) or `Undo`.
- **Save** (R9): the controller → `SetClean` → `OnBreak` → `BreakAll`; at
  the turn's end `OnChanged` → the title loses ` — Edited`.
- **A Save window** (R10): the controller → `FileChoosers::Make(answers)`
  → the bridge's `FolderChooser::Make(adapter)` → `ShowSave` → the window
  answers the adapter → `SaveAnswered` to the controller.
- **The demo's Open window** (R17, R29): the section →
  `FolderChooser::Make(its answers)` → `ShowOpen`.

## State and concurrency

One thread per program, as now. A window owns its own stack and releases
its link before the stack goes; the registry owns the app's stack and
every link, a link going when its last user does; a `Document` owns its
stack, its window going first. A link resets its stack's `StandIns` when
the link goes, so no Typing reversal outlives its `TypingSteps`. A bridge
answer forwards last, as the chooser may be destroyed in it. No library
holds global state.

## Errors

- **Undo:** `std::expected<…, undo::Error>`, as R43 to R49 say.
- **Toolkit:** `toolkit::Error`, unchanged.
- **App framework:** `Refusal`, `ReadFailure` and `errno`s as on master,
  shown as the layer's alerts; `MakeFileChoosers` can't fail (the display
  refuses a window at `ShowSave` and `ShowOpen`, as now).

## Dependencies

None new. Guides: the brief's; `.map` files have no guide.

## Testing

- **`memory`:** `test_memory`, moved.
- **`undo-core`, `undo-api`:** `test_undo_steps`, `test_undo_steps_drops`
  and `test_undo_stack`'s windowless cases, their set-up `InTurns(stack,
  …)` in place of the harness (Unchanged's set-up, spec Definitions); new `test_end_turn`
  (R4) and `test_stand_ins` (R5).
- **Toolkit:** `test_undo_fields`, `test_undo_items`, `test_typing_steps`
  (over an `undo::UndoStack`) and `test_undo_stack`'s window and menu
  cases (over window and app stacks), `test_window` `OnClosed` (R32), two handlers on one window included.
- **`app-framework-*`:** the document tests, moved with their `Covers:`;
  new `test_save_and_open`: both forms over the file-chooser library's
  fakes, a Save and an Open answered and escaped (R10).
- **File-chooser:** `file-chooser-render` over `chooser.h` (R30); R14 by
  the demo's link list.
- **Apps:** unchanged but for set-up (R10, R16); the bundle checks prove
  R16 to R18's links.
- **Gate:** each rule's breach refused, in `check_lines.bats` and the
  bundle checks' tests.
- **Audit:** the target build before review (Q2), the edition check
  (`NEEDED`, R1, R7), the smoke test (Q3).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Undo library, Build |
| R2 | Undo library core, Undo library |
| R3 | Undo library, Memory library, Boundary rules |
| R4 | Undo library (`EndTurn`) |
| R5 | Undo library (`StandIns`), Toolkit undo hooks (`typing_steps`) |
| R6 | Toolkit undo hooks (`stack_link`, `undo_registry`, `undo_items`) |
| R7 | App framework, Build |
| R8 | App framework core, edge and API |
| R9 | App framework (`document.h`) |
| R10 | App framework (`save_and_open.h`, `chooser_bridge`) |
| R11 | Removed |
| R12 | Toolkit undo hooks, Boundary rules |
| R13, R14 | File-chooser library, Build, Boundary rules |
| R15 | Toolkit undo hooks |
| R16 | Apps (Text Editor and Spreadsheet), Build, Boundary rules |
| R17 | Apps (Demo), File-chooser library |
| R18 | Apps (Files), Build |
| R19 | File-operations library, Public headers reviewed |
| R20 | Testing |
| R21 | Gate, Boundary rules |
| R22, R23 | Documents (ADRs 0034, 0035, 0036) |
| R24 to R27 | Documents |
| R28 | Testing |
| R29 | Gate, Documents |
| R30 | File-chooser library, App framework (`chooser_bridge`) |
| R31 | Memory library, Build, Boundary rules |
| R32 | Toolkit undo hooks (`window.h` `OnClosed`), App framework (`DocumentController`) |
| Q1 | Build, Testing |
| Q2, Q3 | Testing (audit, smoke) |
| Q4 | Gate |

## Boundary rules

Each is a `check-lines.sh` rule or a `check-bundles.sh` mode, with a
breach patch in `scripts/breaches/` it refuses, landing in the first
batch.

- **Below the toolkit** (`toolkit-below`, R3, R21, R31): its scope gains `<U>`
  and `<M>`. Breach: `<solibre/toolkit/menu.h>` in `<U>/api/undo_stack.cc`.
- **The toolkit's includes** (`toolkit-escape`, R12, R21): its lists allow
  undo's and memory's entry headers, never `solibre/app-framework/`.
  Breach: `<solibre/app-framework/document.h>` in `<K>/api/window.cc`.
- **Toolkit entry headers** (`toolkit-public-include`): standard names,
  its own, undo's and memory's entry headers; the `memory.h` case moves
  to the memory library (R21): `toolkit-public-include-memory.patch` goes,
  replaced by `library-public-include`'s `memory.h` breach below.
- **Each library behind its entry points** (`library-reach`, R21):
  `REACH_LIBRARIES` gains undo, memory and the app framework, and the
  toolkit's exemption holds for the two file libraries only. Breaches: a
  relative include of `org.solibre.undo/core/undo_steps.h` in
  `<K>/core/typing_steps.h`; of `org.solibre.app-framework/core/document_state.h`
  in `<TE>/run_text_editor.cc`.
- **Entry headers self-contained** (`library-public-include`): memory's
  name standard headers; undo's also undo's and memory's; the app
  framework's also its own, the toolkit's, undo's, memory's,
  `pins_port.h` and `ports.h`; `chooser.h` standard headers alone.
  Breaches: `<solibre/toolkit/error.h>` in `undo_stack.h` and in
  `memory.h`.
- **Pure layers** (`library-core-include`): `<U>/core/` names standard,
  memory's and `error.h`; `<AF>/core/` standard, its own, its entry
  headers, the toolkit's `error.h` and memory's, and in `text_bytes.cc`
  `scene/text_check.h`. Breach: `<solibre/undo/undo_stack.h>` in
  `<U>/core/undo_steps.cc`.
- **The file chooser names nothing above it** (`file-chooser-views-include`,
  R14, R21): no `solibre/app-framework/`. Breach: `<solibre/app-framework/file_chooser.h>`
  in `<FC>/views/folder_chooser.cc`.
- **System headers only in edges** (`cxx-system-include`): `<AF>/sys/`
  joins.
- **Apps' includes** (`app-include`, R16 to R18, R29): Text Editor and
  Spreadsheet name the app framework's, undo's and memory's entry
  headers and `pins_port.h`, and outside tests no `solibre/file-operations/`
  or `folder_chooser.h`; Files and the demo undo's, memory's and both file
  libraries', never the app framework's. Spreadsheet's `core/` names
  standard headers, its own and `<solibre/memory/memory.h>` alone (R21),
  where it named the toolkit's `memory.h`. Breaches:
  `<solibre/file-operations/ports.h>` in `<TE>/run_text_editor.cc`;
  `<solibre/file-chooser/folder_chooser.h>` in `<SS>/run_spreadsheet.cc`;
  `<solibre/app-framework/document.h>` in `<F>/app_undo.cc` and in a demo
  page.
- **Links** (`links`, `app-links`, `visibility`): `APP_LIBRARIES` gains
  undo and the app framework; `allowed_links`: the toolkit the C++
  runtime and undo; undo the C++ runtime; the app framework the C++
  runtime, toolkit, undo and both file libraries; Text Editor and
  Spreadsheet the C++ runtime, toolkit, undo and app framework; Files and the demo the C++ runtime, toolkit, undo and
  both file libraries. Breaches: `UNDO_LINKS` gaining the toolkit;
  `FILES_LINKS` gaining the app framework; `TEXT_EDITOR_LINKS` gaining
  file-operations.
- Outside each component, code and its tests use only its entry points
  and its `tests/support/`.

## Open questions

None.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-24 | Undo library, Toolkit undo hooks, Flows, State | `StandIns` is the stack's one, from `UndoStack::StandIns()`, with `Reset()`; `Ask(bool)` becomes `AskUndo()` and `AskRedo()` | architecture-reviewer 1, 2 |
| 2026-12-24 | App framework, File-chooser library, Apps, Public headers reviewed | `MakeFileChoosers` and `FolderChooser`'s constructor take pins as an optional reference | project-docs-reviewer 2 (ADR 0023) |
| 2026-12-24 | Approach, Documents | No "base library"; Documents adds 0020's Status line, `README.md`'s layout section and `Now:` lines for text-editor R18, spreadsheet R25, file-libraries R9 and R22 | architecture-reviewer 3, project-docs-reviewer 1, 3 to 5 |
| 2026-12-24 | Public headers reviewed, Documents | `FolderView::OpenField`'s nullable pointer is a known exception to ADR 0023; Documents says what `README.md`'s Layout section shows | spec-reviewer 1 (review/spec-5); user, 2026-12-24 |
| 2026-12-25 | Apps (Files), Links | An undo result is dropped with `std::ignore =`, not `static_cast<void>` (clang-tidy refuses it) and not the toolkit's `Ignore`, which stays on toolkit results; `~AppUndo` takes back the stack's handler and step; the Links bullets match `allowed_links`: Text Editor and Spreadsheet link no file-chooser | architecture-reviewer 1, 3; bug-reviewer 2; resource-leak-reviewer 1 (review/rebuild-1) |
| 2026-12-25 | App framework | `Document(toolkit::Application &, memory::MemoryPort &)` keeps its `application`, unused today, so apps' constructors keep master's shape and the document may use it (an alert, a window) without an ABI change; the controller's destructor closes the Save and Open windows it shows and clears the handlers it set; the toolkit asks for the active stack after the turn's `EndTurn`s | architecture-reviewer 2; resource-leak-reviewer 2, 3, 4; bug-reviewer 1 (review/rebuild-1) |
