# Design: text-editor

## Kind of software

Kinds and conventions as in desktop's design (stamps, digests, flags files,
`<bundle>-<layer>` test kinds, `check-lines.sh` rules, Mull, fuzz, the edge
lint), which this design extends:

- **OS components** (the OS components guide): the scene worker and the
  display core stay pure cores with thin edges and one single-threaded loop
  each.
- **A system library** (the Libraries guide): the toolkit's additions,
  behind its public headers and export list.
- **Text Editor and Files,** under the Desktop applications guide at the
  scale of a small application: a pure state core with its ports, views
  that wire widgets to it, and a thin `sys/` edge that only `main.cc`
  names.
- **Build tooling and tests:** the Makefile, protogen, the gates, the
  audit's measurement and the smoke test.

`<D>` is `src/org.solibre.display`; `<C>` and `<W>` are its
`display-core/` and `display-worker/`; `<K>` is `src/org.solibre.toolkit`;
`<F>` is `src/org.solibre.files`; `<TE>` is
`src/org.solibre.text-editor`.

## Approach

**The text.** A text area's text is a `scene::TextRope`, a persistent tree
of chunks shared by the worker and the toolkit
([0011](../../adr/0011-text-area-text-is-a-persistent-chunk-tree.md)). A
set's text stays in its sealed memfd's mapping, which the rope's first
chunks point into, so a 128 MiB set is mapped and checked, never copied.

**Layout by paragraph.** The worker never lays an area out whole.
`AreaLayout` lays out only the paragraphs it shows and edits, each through
the existing `TextLayouter`'s paragraph machinery, uncached, and keeps a
bounded set of them. The height of text not laid out is estimated from the
rope's summaries, linearly in bytes and line breaks, so any range's
estimate is O(log n); a laid paragraph keeps its measured height as a
correction to that estimate. The `Scroller` keeps the offset as for a
`scroll` node; when a correction changes the height above the shown text,
`AreaLayout` reports the change and the `Scroller` shifts by it, so the
shown text moves only when the area scrolls (R45). A paragraph over 16 KiB
is laid out in spans of whole visual lines, each starting at a visual line
start; an edit lays its span out again from the visual line before it until
a line starts where an old one did, shifted by the edit, and keeps the rest.

**Editing.** `AreaEditor`, one per area, holds the caret, selection, press
count, drag and undo steps, and turns keys and presses into edits through
an `AreaLines` port that `AreaLayout` implements. The Text keys and Area
keys tables are one module, `text_keys`, that fields and areas both read;
`UndoHistory`, `CaretBlink` and `PressCounter` are shared by
`FieldEditor` and `AreaEditor`, so R8 and R44 are one rule.

**Telling the app.** Each edit goes to `SceneTrees::ApplyAreaEdit`, which
gives its serial, then to `AppOutbox` as an `area-edited`. While the
connection is full, `AreaEdits` keeps them per area and coalesces at the
limit (R9). A set is applied at its transaction's commit, so a document
window's first frame already holds its text.

**Opening documents.** Files' `Browser` gives a document's path to
`Application::OpenDocument`; the worker checks `open-document` and passes
it to the core, where `AppSessions` asks `AppModel` for the found app that
opens text, activates it as R17 does, and sends `open`, keeping it as a
kept message (R15). Text Editor's state is a pure `EditorState`, whose
effects the views and a `DocumentFiles` port carry out.

**Files' folder list, shared.** Text Editor's Save and Open windows show
Files' sidebar and list, so Files' `Listing`, `Browser`, places, names and
`SysFolders`, and a new `FolderView` (the sidebar and the content column),
move to `<F>/browse/`, a static library that Files and Text Editor both
link. Text Editor names only its entry headers.

Unattended decisions, each with what wasn't chosen:

- **Kept edits in groups.** `AreaEdits` coalesces only the edits kept since
  the last kept message of another kind (`picked`, `open`, `quit`,
  `reopen`, `settings`), so a Save picked while the app hangs writes every
  edit before the pick and none after (R24); R9 and Limits now say so.
  Not chosen: coalescing every kept edit of the area, which moves an edit made after
  a pick before it. The groups stay bounded: at most 256 edits or 64 KiB
  per area across them, and one group per kept message.
- **Optional memfds on the wire.** protogen's memfd byte counts become
  64-bit and a memfd field may be `optional`, sending no descriptor when
  its count is 0: `set-area-text`'s `text` (an empty text) and
  `area-edited`'s `text-memfd` beside its inline `text`. Not chosen: two
  messages for `area-edited`, which the spec's App interface names as one.
- **`opening` from two places.** The worker's `start` gains `opening`, the
  core's knowledge that an `open` waits for this start; the worker also
  sets it when an `open` reached it before it sent the first
  `environment`. Not chosen: the core alone, which can't know when the
  worker sends `environment`.
- **`SetText` gives the text it will set.** `TextArea::SetText(std::string_view)`
  gives `std::expected<AreaText, Error>`, the text `Text()` becomes on
  `area-set`, which Text Editor keeps as the document's saved text; the
  spec's Toolkit API now says so. Not chosen: an `OnSet` handler, a call
  the spec's Toolkit API doesn't list.
- **One set outstanding per area.** The toolkit sends a `set-area-text`
  only once the last one's answer has come, keeping the newest waiting
  one, sent then with the serial its answer left; the worker keeps the
  newest answer per area, sent before that area's kept edits. Not chosen:
  answers kept in a queue, which an app that sets without reading grows.
- **A refused set's window.** The document window and its set are one
  transaction, so the window is first shown holding its text; a set
  refused `memory` closes a window already shown, as R22 now says. Not
  chosen: hidden windows, which the toolkit doesn't have.
- **A long paragraph's spans** take the paragraph's base direction (UAX
  #9's from its first strong character, found once per paragraph); an
  explicit embedding or isolate open across a span's start is not carried
  into it. Not chosen: bidi over the whole 1 MiB paragraph per key, past
  Q3's 33 ms.
- **Save writes a new file and renames it over the old** (`.<name>.` and
  six random characters, `O_CREAT | O_EXCL`, mode set by `fchmod`, written,
  `fsync`, then `renameat`), and the document takes the new inode. A
  failure removes the new file. Not chosen: writing in place, which a
  failure leaves cut short (R24); `O_TMPFILE` with `linkat`, which needs
  `/proc` or a capability.
- **Files' folder list as a library in Files' source,** `<F>/browse/`. Not
  chosen: a new component, which adds a folder and its docs for one user;
  a copy in Text Editor; the list in the toolkit, beyond the spec's
  Toolkit API. Its namespace is `solibre::files` (ADR 0003): it stays
  Files' component, which Text Editor links, as R18 now allows. The Save
  and Open windows' icons are Files' built-in bundle's, by `paths.h`'s
  `system-current-applications-app-name-app` with `files`, since Edition
  layout gives Text Editor no others; `edition_image.bats` checks each
  icon Text Editor uses is there.
- **Any connection but the desktop's may send `open-document`,** the test
  client's included. Not chosen: found apps only, which nothing in the
  spec asks.

## Components

### Documents

- **Job:** R1 (the first commit), R34, R35, R38.
- **Interface:** gui.md (R1); the README; `<TE>/docs/`; the toolkit's,
  display's and Files' pages (Files' explanation page covers `browse/`);
  `docs/README.md`; each earlier spec's `Now: text-editor R<n>` lines and
  change log rows, in the commit of the part each describes. Besides R38's
  list, the design adds: toolkit-demo R49 (`Now: text-editor R11`),
  desktop R15 and R17 (`Now: text-editor R14, R16`), desktop R28 (`Now:
  text-editor R15`) and desktop's Files window (`Now: text-editor` Save
  and Open windows: its list is shared); a row in desktop's design change
  log for `app-include`, which now lets Text Editor name Files' `browse/`
  entry headers as a standing rule, not a named breach.

### Schemas and generator: `<D>/protocol/`, `tools/protogen/`

- **Job:** the App interface's wire; R14 to R16's worker messages.
- **Interface:** protogen: memfd byte counts `u64`, bounded by
  2^63 − 1; `optional=true` on a memfd field. `app.kdl` version 4 as the
  spec's App interface, `area-edited`'s inline `text` (`max=8192`) and
  optional `text-memfd`. `worker.kdl` version 4:

  | Message | From | Fields |
  | --- | --- | --- |
  | `start` | core | gains `opening` |
  | `open` | core | `path` (1 to 4,095 bytes) |
  | `open-document` | worker | `path` (1 to 4,095 bytes) |
  | `raise-window` | worker | as version 3's, now from any worker for its connection's `normal` window |

### Scene rules: `<D>/scene/`

- **Job:** R2's text, R9's and R15's limits, the `text-area` tree rules
  and role.
- **Interface:** `text_rope.h` (new, pure): `TextRope`, persistent;
  `Size()`, `Breaks()`; `Replace(start, end, const TextRope &) ->
  std::expected<TextRope, NoMemory>`; `Slice(start, end)`; `ForEachChunk(start,
  end, visit)`; `ParagraphStart(index)`, `ParagraphOf(byte)` by the
  summaries; `operator==`, skipping shared nodes; `FromMapping(keeper,
  bytes)`, the keeper a `std::shared_ptr<const void>` holding the mapping
  alive, which `scene_tree` makes from `shared/sealed.h`'s `Mapping` at
  the boundary, and `FromBytes(bytes)`; every allocation through a
  `RopeAllocator` (`Allocate(bytes) -> pointer or null`) it is given.
  `IsText(chunks)`: valid UTF-8 and no NUL. `limits.h`: Limits' new rows.
  `rules.h`: a `text-area`'s parent rules are a field's; 4 per window.
  Roles gain `text-area`. `kept_messages.h`: `open` with its path, 8 in
  order, a ninth dropped.
- **Entry points:** as now, and `text_rope.h`.

### Drawing and render: `<D>/drawing/`, `<D>/render/`

- **Job:** R30.
- **Interface:** `theme`'s required roles gain Theme additions and the
  `mono` token.

### Scene worker core: `<W>/core/`

- **Job:** R2 to R11, R42 to R45, R14's and R16's worker side.
- **Depends on:** as now.
- **Interface:**
  - `text_layout`: `LayParagraph(chunk text, font, width, base direction,
    TextMode)` → a `TextLayout` of one paragraph or span, uncached;
    `TextMode::kArea` makes R3's tab stops (a tab's advance resolved as
    its line is filled, from the line's start) and U+FFFD for controls.
  - `area_layout` (new): `AreaLayout(width, font, TextLayouter &)`, holding
    no text: each call that reads the text takes the current rope as a
    `const TextRope &` from `SceneTrees`, its one owner. The laid
    paragraphs and spans by start byte (bounded: the shown
    ones, the caret's, and at most 64 more, least recently used dropped),
    the estimate, `ContentHeight(rope)`, `LinesIn(rope, offset, height)`,
    `Edited(rope after, start, end, inserted size) -> height change above a
    given offset`, `SetText(rope)`, `SetWidth`; implements `AreaLines` over
    a given rope for the editor:
    the boundary nearest a point, a byte's caret place and visual line,
    the line above and below at an x, a visual line's ends, the word
    segments and paragraph around a byte.
  - `area_editor` (new): `AreaEditor`: `Key(TextCommand, shift, now)`,
    `Insert(text, now)`, `PressAt(point, shift, count)`, `DragTo(point)`,
    `AutoScroll(now)` (R6's 50 ms), `Undo`, `Redo`, `TextSet()` (R10),
    each giving an `AreaChange {start, end, TextRope inserted}` or none;
    each takes the current rope (`const TextRope &`, from `SceneTrees`)
    and `AreaLines` as parameters, and holds no copy of the text;
    `Reveal()` (R7); `NextDeadline()`.
  - `undo_history` (new): `UndoHistory<Text>`, a template over the step's
    text type: steps of `{start, removed, inserted, caret and anchor before
    and after}`, 100 at most, typing merged by R8; `Clear()`. Areas use
    `UndoHistory<TextRope>` (rope slices), fields
    `UndoHistory<std::string>`, so a field never builds a rope. `caret_blink` and `press_counter`
    (new) hold R28's blink and R32's and R6's counts, moved out of
    `FieldEditor`.
  - `text_keys` (new): `TextCommandOf(keysym, Modifiers, Target) ->
    std::optional<TextCommand>`, the Text keys and Area keys tables.
  - `field_editor`: R42's keys through `text_keys`; R44's undo through
    `UndoHistory`, cleared by `TextChanged`.
  - `interaction`: tracks Super and Alt beside Shift and Control; takes
    `text_keys`' keys on a focused field or area (R43), Enter and Tab on
    an area, and no Ctrl key; gives `AreaEdit` effects (keys, text,
    presses with the area's count, drags); the I-beam over an enabled
    area but its bar (R4); areas are scroll targets.
  - `scene_tree`: the `text-area` kind, `set-text-area`; the one owner of
    each area's rope, which `Text(window, node) -> const TextRope &` gives
    the layout and editor; `set-area-text`
    maps its memfd (`MapSealed`, the write seal required), checks
    `IsText` (else a protocol error) and its `seen` (newer is a protocol
    error), and applies at commit (R10), giving `area-set` or
    `area-refused`; `ApplyAreaEdit(window, node, change) -> serial` into
    the pending and committed trees, which share the rope.
  - `layout`, `frame`, `scene_draw`: an area's box as a field's; its shown
    lines, selection, caret and bar from `AreaLayout`.
  - `window_scene`: owns each area's `AreaLayout`, `AreaEditor` and
    `Scroller`, applies `AreaEdit`s, calls `Scroller::Shift` with
    `AreaLayout`'s height changes, and drops them with the node.
  - `area_edits` (new, pure): `AreaEdits`, one per area in `AppOutbox`:
    `Add(serial, change, text after)`, `Barrier()` at another kept
    message, `Take()`; coalescing a group by R9 (Approach).
  - `app_outbox`: each area's newest answer, then its `AreaEdits`, in
    the order kept; `open`s by `KeptMessages`; an `area-edited`'s text
    inline up to 8,192 bytes, else a memfd it seals.
  - `app_role`: `open-document` from any app but the desktop (R14's path
    rules, else a protocol error); `raise-window` from any app.
  - `worker`: sends `open-document` and `raise-window` to the core; hands
    `open` to the outbox; `environment`'s `opening` (Approach).
- **Entry points:** as now: each header in `<W>/core/`, by `core/<name>.h`.

### Display core: `<C>/core/`

- **Job:** R13, R14 to R16's core side; its Messages row.
- **Interface:** `manifest`: `opens`, `text` only, else `invalid opens`;
  `found_apps`: `FoundApp` gains `opens_text`; `app_model`: `Opener() ->
  index or none`, the first in dock order; `app_sessions`:
  `OpenDocument(path, now)` (running: `SendToApp(open)`; not: `Activate`,
  the `open` kept until its worker's channel, `start`'s `opening` set;
  pending: kept; at most 8 kept per app in order, a ninth dropped (R15);
  a failed start drops its kept `open`s; none: `Print`),
  and `RaiseWindow(app, key)` through `RaiseAndFocus`; `workers`:
  `WorkerState::Check` gains `raise-window` from any worker, the window a
  `normal` one of that worker's connection, and `open-document` from any
  worker but the desktop's, its path absolute and 1 to 4,095 bytes; any
  other is a protocol error (scene-workers R35), as R14 says.
- **Entry points:** as now.

### Toolkit: `<K>/`

- **Job:** R12, the Toolkit API's additions, R36.
- **Depends on:** as now; `core/` also on `scene/text_rope.h`.
- **Interface:**
  - Public: `area_text.h` (new): `AreaText`, a handle to a rope: `Size()`,
    `Chunks()` (a range of `std::string_view`), `Copy(begin, end) ->
    std::expected<std::string, Error>`, `operator==`. `text_area.h`
    (new): `TextArea` as Toolkit API, `SetText(std::string_view) ->
    std::expected<AreaText, Error>`, `Text() -> const AreaText &`,
    `OnEdited(handler(start, end, const AreaText &inserted))`,
    `OnRefused(handler(AreaRefusal))`. `Application`: `OnOpen`,
    `StartedToOpen`, `OpenDocument`; `Window::Raise`; `error.h` gains
    `kTextInvalid`, `kNoMemory`, `kPathInvalid`; `types.h` gains
    `AreaRefusal` and `Environment::opening`.
  - `core/area_copy` (new): `AreaCopy`, one per area: the copy, the last
    applied serial, the outstanding and waiting sets; `Apply(area-edited)
    -> std::expected<…, NoMemory>`, `Answered(set or refused)`, `Replay()`
    (R12's new session: the text again, `seen` 0).
  - `core/dispatch`: `area-edited`, `area-set`, `area-refused` and `open`
    to their events; `ToolkitCore` ends `Run` with `out of memory` when
    `Apply` can't hold, and keeps `open`s until `OnOpen` is set.
  - `core/ports.h`: `TextMemory` (`Seal(text)` and `Map(memfd)`), which
    `sys/` implements over `shared/sealed.h`.
- **Entry points:** as now, and the two new public headers.

### Files: `<F>/`

- **Job:** R17.
- **Interface:**
  - `browse/` (moved from `core/` and `sys/`, a static library in
    `solibre::files`): `core/`'s
    `Listing`, `Browser`, `PlaceName`, `DisplayName`, `Printable`,
    `SizeText` and `FolderSource`; `Browser::Click` and `Enter` give an
    `Activation` (none, folder shown, or a document's path, R17's valid
    UTF-8 rule); `sys/folders`; `folder_view` (new): `FolderView`, the
    sidebar and content column over a `Browser`, with `OnActivated` and
    icons from a folder it is given.
  - `files_window`: the toolbar and title around a `FolderView`; a
    document's activation calls `Application::OpenDocument`.
- **Entry points:** `main.cc`; for Files' and Text Editor's code and
  tests, `browse/core/browser.h`, `browse/core/listing.h`,
  `browse/core/files_ports.h` (`FolderSource`, `Entry`, `Kind`, which
  Text Editor's tests fake), `browse/folder_view.h`, and from `sys/` and
  `main.cc` only
  `browse/sys/folders.h`.

### Text Editor: `<TE>/`

- **Job:** R18 to R29.
- **Depends on:** the toolkit's public API and Files' `browse/` entry
  headers; `sys/` on libc and `<solibre/paths.h>`.
- **Interface:**
  - `core/` (pure): `document_text`: `Decode(mutable bytes) ->
    std::expected<Decoded {size, Ending}, NotText>` in place (R23);
    `Encoder`, LF to the ending chunk by chunk. `editor_ports.h`:
    `DocumentFiles`: `Read(path) -> std::expected<FileBytes {bytes, FileId},
    ReadFailure>` (`kNotAFile`, `kNoMemory`, `errno`); `Save(target,
    chunks, Replace) -> std::expected<FileId, int>`; `Exists(folder,
    name)`. `editor_state`: `EditorState`, the documents (file, `FileId`,
    ending, untitled number, edited), the window that last had keyboard
    focus, each document's Save window or alert, the Open window and the
    quit sequence; each call (`New`, `Open(path)`, `Focused`, `Edited`,
    `Close`, `Save`, `SaveAs`, `SaveChosen`, `Alert(button)`, `Quit`,
    the results of `Read` and `Save`) gives `Effects`; `titles` (R20);
    `save_name` (Save's enabled rule).
  - `document_model` (view model, one per document, beside
    `document_window`): owns the document's saved `AreaText`, set to
    `SetText`'s result when `SetText` returns (the window's set is in its
    first transaction, so no `OnEdited` comes before `area-set`) and to
    the text saved on
    `EditorState`'s save result; on each `OnEdited` it compares `Text()`
    with it and gives the result to `EditorState::Edited`.
  - Views: `document_window` (the window and its `TextArea`, wired to its
    `document_model`), `file_dialog` (the Save and
    Open windows over `FolderView`), `alert_window`, `editor_menu` (File
    menu and its states); `editor_main` wires them to `EditorState`'s
    effects and the `DocumentFiles` it is given.
  - `sys/document_files`: `SysDocumentFiles`: `openat` with `O_NOFOLLOW |
    O_NONBLOCK | O_CLOEXEC`, `fstat` (a symlink's `ELOOP` and anything not
    regular are `kNotAFile`), a buffer grown by `realloc` (`kNoMemory`
    when it fails); Save as Approach says.
  - `run_text_editor`: `RunTextEditor(application, files, home, say)`, the
    whole run and Messages' lines; `main.cc` gives it `SysDocumentFiles`,
    `SysFolders`, the home folder and standard error.
- **Entry points:** `main.cc`; tests use `core/*.h`, `sys/*.h`, the view
  headers and `run_text_editor.h`.

### Bundle files and icons

- **Job:** R18's manifest and icon, R30.
- **Interface:** `<TE>/manifest.kdl`, `<TE>/icons/text-editor.svg`;
  `<D>/themes/solibre.kdl` gains Theme additions.

### Build: the Makefile

- **Job:** R31, R32.
- **Interface:** `files-browse` objects as a static archive Files and Text
  Editor link; Text Editor linked to the toolkit's bundle folder, its stamp
  on the toolkit library's digest; its icon rule; `STAGE_EDITION` stages
  Edition layout; test kinds `text-editor-core`, `text-editor-sys`,
  `text-editor-render`, `files-browse`; `update-references` runs the new
  render kinds.

### Smoke test: `scripts/smoke-desktop.sh`

- **Job:** R41, Q4, Q5.
- **Interface:** writes `notes.txt` before boot 2's rows; each row of Smoke
  test a step function after `app about`, polling its pass condition by
  one deadline per send, as desktop's design says. The first rebuild
  entry that adds a row times a full run first; past 7 minutes, the
  user is asked with the rows' seconds.

### Gates and tests

- **Job:** Testing, Boundary rules, R39, R40, Q1 to Q3, Q6, Q7.
- **Interface:** `scripts/check`: the new rules; `CXX_FOLDERS` gains
  `<TE>` and its tests; `# No guide` for the manifest, SVG and PAM files.
  `scripts/audit`: harnesses `fuzz_text_area.cc` and `fuzz_document.cc`
  (Q2), version 4 seeds, Mull subjects, and `text-area-speed` (Q3), a
  native program over the worker's core and the toolkit's `AreaCopy`.

## Boundary types

- **App to worker:** `set-area-text`'s memfd becomes a `Mapping` in
  `scene_tree`, then a `TextRope` once `IsText`; `area-edited` leaves
  `AppOutbox` as the protocol message.
- **Worker to toolkit:** `area-edited` becomes `AreaCopy`'s rope change in
  `core/dispatch`; apps see `AreaText`, never a `scene::` type.
- **Keys:** keysyms and modifiers become `TextCommand` in `text_keys`.
- **Documents:** file bytes become `FileBytes` in `<TE>/sys`, then text and
  an `Ending` in `Decode`; `AreaText` chunks become file bytes through
  `Encoder` and `DocumentFiles::Save`.
- **Folders:** `dirent` and `struct stat` become `Entry` in
  `browse/sys/folders`, as now.

## Flows

- **Typing** (R5, R7 to R9, R11, R45): `key` → `Interaction` (Text keys,
  insert) → `AreaEdit` → `WindowScene` → `AreaEditor` → `AreaChange` →
  `SceneTrees::ApplyAreaEdit` (serial; the rope after) →
  `AreaLayout::Edited(rope after, …)` (its paragraph or span) →
  `Scroller::Shift`, `Reveal` → frame; the change →
  `AppOutbox` (sent, or kept in `AreaEdits`) → the toolkit's `Dispatch` →
  `AreaCopy::Apply` → `OnEdited` → `document_model` → `EditorState::Edited`
  and the title. `WindowScene` reads the current rope from `SceneTrees`
  for each `AreaEditor` and `AreaLayout` call.
- **Setting** (R10, R12, R22): `SetText` → `TextMemory::Seal` →
  `set-area-text` in the window's transaction → `scene_tree` maps and
  checks → at commit, `seen` → the rope over the mapping, `AreaLayout` and
  `AreaEditor` reset → `area-set` → `AreaCopy::Answered` → `Text()`.
- **Opening** (R14, R15, R17, R19, R22): Files' `FolderView` → `Browser`
  activation → `OpenDocument` → worker `AppRole` → `open-document` →
  `WorkerState::Check` → `AppSessions::OpenDocument` → `AppModel::Opener`
  → `open` (or a start with `opening`) → Text Editor's worker's outbox,
  after `environment` → `OnOpen` → `EditorState::Open` → `Read` → `Decode`
  → a document window and `SetText`, or an alert.
- **Saving** (R24, R25, R27): a pick or the Save window → `EditorState`
  → `Save` effect with `Text()` as it stands → `Encoder` and
  `DocumentFiles::Save` → `EditorState`'s result → `document_model`'s
  saved text, title, or the Save failed alert.
- **Quit** (R28): `quit` → `OnQuit` gives false while a document is edited
  or a window of Text Editor's is shown → `EditorState::Quit` closes them
  and walks the edited documents → `Application::Quit(0)`.
- **Undo** (R8, R44): Super+Z → `text_keys` → `UndoHistory` → an edit as
  any other.

## State and concurrency

- **Worker:** single-threaded. `SceneTrees` alone owns each area's rope
  and serial (its pending and committed trees share the root);
  `AreaEditor` its caret, selection, press and undo steps, `AreaLayout`
  its laid paragraphs and estimate, neither holding the text; `Scroller`
  its offset; `AppOutbox` its kept edits and answers.
- **Core:** single-threaded; `AppSessions` owns opens kept for a worker
  with no channel, 8 per app.
- **Text Editor's documents:** `EditorState` owns each document's file,
  ending and edited flag; its `document_model` the saved text.
- **Toolkit:** the thread of `Run` owns each `AreaCopy`, held by its
  `TextArea`'s node state.
- **Text Editor:** single-threaded; `EditorState` is owned by
  `editor_main`; reads and saves run on the loop's thread, while the
  worker goes on editing (R11).

## Errors

- **Worker:** a broken `text-area` rule, a text that isn't text, a newer
  `seen`, or a bad `open-document` is a protocol error; a set it can't hold
  is `area-refused` `memory`; an edit it can't hold changes nothing.
- **Core:** a worker breaking a new rule is `worker <pid>: <problem>` and
  `SIGKILL`; no opener is its Messages line.
- **Toolkit:** `Error` values; an `area-edited` it can't hold ends `Run`
  with `LastFailure()` `out of memory`.
- **Text Editor:** `ReadFailure`, `NotText`, `errno` and refusals become
  its alerts in `EditorState`; `run_text_editor` prints Messages' lines.

## Dependencies

None new. Guides: the brief's; KDL, SVG and PAM have none (Q7).

## Testing

- **Gate (native, sanitized, and again for coverage):**
  - `scene-rules`: `TextRope` (edits at every place, sharing, `==` over
    shared and unshared trees, each failing allocation changing nothing,
    `IsText`), the new limits and rules.
  - `worker-core`: `AreaLayout` (estimates, spans relaid to their
    realignment, `Shift` keeping the shown text), `AreaEditor` and
    `text_keys` (every row of Text keys and Area keys, R6's counts and
    50 ms against a fake clock, R8's merge and 100 steps), `field_editor`
    (R42, R44), `interaction` (Ctrl to the app, Enter and Tab),
    `scene_tree` (R10's cases, mapped and refused), `AreaEdits` (R9's
    coalescing, a group per barrier, the 64 KiB), `app_outbox`, `app_role`.
  - `worker-render`: `text area` (Reference cases).
  - `display-core`: `manifest`, `app_model::Opener`, `app_sessions` (each
    R14 case, R15's eighth and ninth kept for a pending start, a failed
    start), `workers` (`open-document` with a relative path, a 4,096-byte
    path and from the desktop's worker each a protocol error).
  - `toolkit-core`, `toolkit-api`: `AreaCopy` and R12 against a fake
    worker, a failing allocation ending `Run`, `OnOpen`'s early opens,
    `OpenDocument`, `Raise`.
  - `files-browse`, `files-core`, `files-render`: R17, `FolderView`, the
    moved tests, `files downloads`.
  - `text-editor-core`: `Decode` and `Encoder` (R23's endings), `EditorState`
    (R19 to R28, every alert and the quit walk), `document_model` (saved
    text when `SetText` returns and on a save); `text-editor-sys` over a
    real temporary folder (a symlink, a FIFO, a directory, a mode kept, a
    failed write leaving the file); `text-editor-render`: Reference cases
    and the run's lines.
  - bats: `edition_image.bats` (R31, R13's `opens`, each Files icon Text
    Editor loads present in Files' bundle), `make_noop_build.bats`
    and `component_rebuilds.bats` (R32), `check_lines.bats` for the new
    rules.
- **Audit:** the harnesses (Q2), Mull and gcovr (Q1), `text-area-speed`
  (Q3), the smoke test (Q4, Q5).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Documents |
| R2 | Scene rules (`text_rope`), Scene worker core (`area_layout`, `scene_tree`, `frame`) |
| R3 | Scene worker core (`text_layout`) |
| R4 | Scene worker core (`interaction`, `frame`), Scene rules |
| R5 | Scene worker core (`interaction`, `area_editor`, `text_keys`) |
| R6 | Scene worker core (`area_editor`, `press_counter`, `interaction`) |
| R7 | Scene worker core (`area_editor`, `window_scene`) |
| R8 | Scene worker core (`undo_history`, `area_editor`) |
| R9 | Scene worker core (`scene_tree`, `area_edits`, `app_outbox`), Schemas |
| R10 | Scene worker core (`scene_tree`), Scene rules, Schemas |
| R11 | Scene worker core |
| R12 | Toolkit |
| R13 | Display core (`manifest`), Gates and tests |
| R14 | Schemas, Scene worker core (`app_role`, `worker`), Display core (`app_model`, `app_sessions`, `workers`), Toolkit |
| R15 | Scene rules (`kept_messages`), Scene worker core (`app_outbox`), Display core (`app_sessions`) |
| R16 | Schemas, Scene worker core (`app_role`), Display core (`workers`, `app_sessions`), Toolkit |
| R17 | Files |
| R18 | Text Editor, Bundle files and icons, Build |
| R19 | Text Editor (`editor_state`, `editor_main`), Toolkit |
| R20 | Text Editor (`titles`, `document_window`, `document_model`) |
| R21 | Text Editor (`editor_state`, `editor_menu`) |
| R22 | Text Editor (`editor_state`, `document_text`, `sys/document_files`), Toolkit |
| R23 | Text Editor (`document_text`) |
| R24 | Text Editor (`editor_state`, `sys/document_files`), Scene worker core (`area_edits`) |
| R25 | Text Editor (`file_dialog`, `editor_state`, `save_name`), Files (`browse/`) |
| R26 | Text Editor (`file_dialog`, `editor_state`), Files (`browse/`) |
| R27 | Text Editor (`editor_state`, `alert_window`) |
| R28 | Text Editor (`editor_state`), Toolkit |
| R29 | Text Editor (`run_text_editor`) |
| R30 | Bundle files and icons, Drawing and render |
| R31 | Build, Gates and tests |
| R32 | Build, Gates and tests |
| R33 | Every component |
| R34 | Documents |
| R35 | Documents |
| R36 | Toolkit, Documents |
| R37 | Boundary rules |
| R38 | Documents |
| R39 | Gates and tests |
| R40 | Gates and tests, Build |
| R41 | Smoke test |
| R42 | Scene worker core (`text_keys`, `interaction`, `field_editor`) |
| R43 | Scene worker core (`interaction`), Display core (`shortcuts`, unchanged) |
| R44 | Scene worker core (`field_editor`, `undo_history`) |
| R45 | Scene worker core (`area_layout`, `window_scene`), Scene rules (`text_rope`) |
| Q1 | Gates and tests |
| Q2 | Gates and tests |
| Q3 | Gates and tests (`text-area-speed`) |
| Q4 | Smoke test |
| Q5 | Smoke test |
| Q6 | Boundary rules |
| Q7 | Gates and tests |

## Boundary rules

Each is a `check-lines.sh` rule run by `scripts/check` unless it says
otherwise; the earlier rules stand. Each new or widened rule is written,
and seen to fail on a planted breach, before the code it covers.

- **Scene rules are pure** (`scene-include`): `text_rope` too, standard
  headers alone.
- **The display core names two scene headers** (`display-escape`):
  unchanged, so the core never names `text_rope.h`.
- **The toolkit's layers** (`toolkit-escape`): unchanged lists; `core/`
  names `scene/text_rope.h` as it names `scene/`.
- **The toolkit's public headers are self-contained**
  (`toolkit-public-include`): over the two new headers; `AreaText` names
  a `detail::` declaration only.
- **Apps use only the toolkit's public API** (`app-include`): over `<TE>`
  as over Files, `core/`, `sys/`, views and `main.cc` alike; besides,
  Text Editor's and Files' files and tests may name Files' `browse/` entry
  headers, `browse/sys/folders.h` from `sys/`, `main.cc` and tests only.
  `browse/core/` names standard headers and its own `core/`;
  `browse/sys/` also system headers and `<solibre/paths.h>`;
  `folder_view` also the toolkit's public headers. `cxx-system-include`
  allows system headers in `<TE>/sys/` and `<F>/browse/sys/`.
- **Each program speaks only its interfaces** (`program-protocol`):
  unchanged; Text Editor and `browse/` name no `protocol/` header.
- **No Wayland or X11** (`no-foreign-display`): also over `<TE>`.
- **The worker opens no path** (R37, `worker-sandboxed`): its allow-list
  is unchanged.
- **Links** (audit, `edition_image.bats`): `text-editor` `NEEDED` only
  `libc.so`, `libc++.so.1` and the toolkit; `display-core` and both helpers
  gain none.
- **The helpers stay small** (Q6): `helper sizes` at 2,000, unchanged.
- **No path literal:** the opengrep rule covers `<TE>`.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-06 | Scene worker core | `SceneTrees` alone owns an area's rope; `AreaLayout` and `AreaEditor` take it per call | architecture-reviewer 1 |
| 2026-12-06 | Scene worker core | `UndoHistory` a template over its text type | architecture-reviewer 4 |
| 2026-12-06 | Files | `files_ports.h` an entry point; `browse/` in `solibre::files` | architecture-reviewer 5, project-docs-reviewer 3 |
| 2026-12-06 | Text Editor | `document_model` owns the saved text | architecture-reviewer 6 |
| 2026-12-06 | Scene rules | `FromMapping` takes a standard-type keeper | architecture-reviewer 7 |
| 2026-12-06 | Display core | Kept opens bounded at 8 per app; `open-document` path and sender checked | architecture-reviewer 8, project-docs-reviewer 1 |
| 2026-12-06 | Gates and tests | `edition_image.bats` checks the Files icons Text Editor loads | architecture-reviewer 9 |
| 2026-12-06 | Documents | Desktop design's `app-include` change log row; spec R18 allows `browse/` | project-docs-reviewer 2 |
| 2026-12-06 | Approach | R9, R22 and the Toolkit API amended to match the unattended decisions | architecture-reviewer 2, 3 |
