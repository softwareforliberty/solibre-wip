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

`<D>` is `src/services/org.solibre.display`; `<C>` and `<W>` are its
`display-core/` and `display-worker/`; `<K>` is `src/libraries/org.solibre.toolkit`;
`<F>` is `src/applications/org.solibre.files`; `<TE>` is
`src/applications/org.solibre.text-editor`.

## Approach

**The text.** A text area's text is a `scene::TextRope`, a persistent tree
of chunks shared by the worker and the toolkit
([0011](../../adr/0011-text-area-text-is-a-persistent-chunk-tree.md)):
a `TextRope` value is a pointer to a shared immutable root, so copying it
costs O(1), and each node sums its bytes and line breaks, so an edit, a
paragraph's start and any range's height estimate cost O(log n). A
set's text stays in its sealed memfd's mapping, which the rope's first
chunks point into, so a 128 MiB set is mapped and checked, never copied.
`IsText` checks ASCII runs 16 bytes at a time with the compiler's vector
types and any other sequence by a lookup validator over 16 bytes: NEON
on aarch64, and on x86-64, whose image is built for the SSE2 baseline, an
SSSE3 `pshufb` one chosen once at run time by CPUID; a CPU with neither
takes the scalar path. Every path the build machine can run is tested
against a reference, and `text-area-speed` times Q3's first frame on the
scalar path as well as the native one. Each side checks a text once: the
toolkit in `SetText`, the worker on the mapping.

**Layout by paragraph.** The worker never lays an area out whole.
`AreaLayout` lays out only the paragraphs it shows and edits, each through
the existing `TextLayouter`'s paragraph machinery, uncached, and keeps a
bounded set of them. The height of text not laid out is estimated from the
rope's summaries, linearly in bytes and line breaks, so any range's
estimate is O(log n); a laid paragraph keeps its measured height as a
correction to that estimate. The `Scroller` keeps the offset as for a
`scroll` node; when a correction changes the height above the shown text,
`AreaLayout` reports the change and the `Scroller` shifts by it, so the
shown text moves only when the area scrolls (R45). An area has the rope's
`Breaks() + 1` paragraphs, the last possibly empty, so `text_layout` gains
no area-only flag for a trailing line break. A paragraph over 16 KiB is
laid out in spans, each from an anchor (spec Definitions; the paragraph's
start for the first) to the next, so a span is a pure function of the
text, never of what was laid or dropped before. `AreaLayout` finds a
grid point's anchor exactly as the spec defines it, a UAX #14 scan begun
64 bytes before the point, going on to the paragraph's end when no
opportunity comes sooner. It finds the span holding a byte by walking
back from the grid point at or before it, one grid point at a time, each
step scanning only up to the point above it, until an anchor lies at or
before the byte or the paragraph's start is reached, and keeps each laid
span's anchors rather than scanning back. An edit drops the laid spans
of its paragraph from the span it touches on, as anchors after it may
move, and lays again only those shown or holding the caret.

**Editing.** `AreaEditor`, one per area, holds the caret, selection, press
count, drag and undo steps, and turns keys and presses into edits through
an `AreaLines` port that `AreaLayout` implements. The Text keys and Area
keys tables are one module, `text_keys`, that fields and areas both read;
`UndoHistory`, `CaretBlink` and `PressCounter` are shared by
`FieldEditor` and `AreaEditor`, so R8 and R44 are one rule.

**Telling the app.** Each edit goes to `SceneTrees::ApplyAreaEdit`, which
gives its serial, then to `AppOutbox` as an `AreaChange` (its inserted
text a rope slice). While the connection is full, `AreaEdits` keeps those
changes per area and coalesces at the limit (R9); only the outbox's send
step turns a change into an `area-edited`, its text inline up to 8,192
bytes, else in a memfd sealed through `WorkerOutput` as it is sent, so
nothing kept holds a descriptor. A set is decided and applied at its
transaction's commit, so a document window's first frame already holds
its text.

**Opening documents.** Files' `Browser` gives a document's path to
`Application::OpenDocument`; the worker checks `open-document` and passes
it to the core, where `AppSessions` asks `AppModel` for the found app that
opens text, starts it if it is stopped (desktop R17's start), never
activating a running or pending one, which would send `reopen`, and sends
`open`, keeping it as a kept message (R15). Text Editor's state is a pure `EditorState`, whose
effects the views and a `DocumentFiles` port carry out.

**Files' folder list, shared.** Text Editor's Save and Open windows show
Files' sidebar and list, so Files' `Listing`, `Browser`, places, names and
`SysFolders`, and a new `FolderView` (the sidebar and the content column),
move to `<F>/browse/`, a set of objects that Files and Text Editor both
link. Text Editor names only its entry headers.

Now: file-libraries R8, R9: Files' `browse/` folder is gone. Its code is the
file-operations and file-chooser libraries
(`src/libraries/org.solibre.file-operations/` and
`src/libraries/org.solibre.file-chooser/`), which Files, Text Editor and
Spreadsheet name through entry-point headers only; read each `browse/` below
as that library.

Unattended decisions, each with what wasn't chosen:

- **Kept edits in groups.** `AreaEdits` coalesces only the edits kept since
  the last kept message of another kind (`picked`, `open`, `quit`,
  `reopen`, `settings`, and an area's kept `area-set` or `area-refused`),
  so a Save picked while the app hangs writes every
  edit before the pick and none after (R24); R9 and Limits now say so.
  Not chosen: coalescing every kept edit of the area, which moves an edit made after
  a pick before it. The groups stay bounded: at most 256 edits or 64 KiB
  per area across them, and one group per kept message.
- **Optional memfds on the wire.** protogen's memfd byte counts become
  64-bit and a memfd field may be `optional`, sending no descriptor when
  its count is 0: `set-area-text`'s `text` (an empty text) and
  `area-edited`'s `text-memfd` beside its inline `text`. Not chosen: two
  messages for `area-edited`, which the spec's App interface names as one.
- **`area-edited`'s memfd made at send.** `AreaEdits` keeps `AreaChange`s,
  never protocol messages, and the outbox seals a memfd for a long
  insertion only as it writes that message, so `AppOutbox`'s kept queue
  needs no copyable descriptor. Not chosen: runs of inline pieces (the
  spike's), which put a 100 MiB undo on the wire as 12,800 messages,
  coalesce pieces rather than edits, and go against gui.md's Transport
  line; a copyable shared-descriptor type in protogen, which keeps a
  descriptor open for each kept long edit.
- **The tree, not a flat table.** `TextRope` stays ADR 0011's balanced
  tree. Not chosen: the spike's flat table of 64 KiB chunks, 11 to 20 µs
  an edit at 128 MiB but rebuilt whole on each edit, so about 1 ms at
  8 GiB and more past it, against R45 at any size memory allows, and
  copied chunk by chunk unless held behind one more pointer.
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
  one, sent then with the serial its answer left; the worker keeps only
  the newest answer per area, which takes its place in the outbox's one
  queue where it was kept and is a barrier like any other kept message
  (R9), so edits kept before it are sent before it. Not chosen:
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
  entry headers as a standing rule, not a named breach; and a row in
  toolkit-demo's design change log for `scene-include`, which now allows
  the compiler's intrinsic headers (`arm_neon.h`, `tmmintrin.h`,
  `cpuid.h`) in `text_check.cc` alone.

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
- **Interface:** `text_rope.h` (new, pure): `TextRope`, persistent, a
  pointer to a shared root (Approach);
  `Size()`, `Breaks()`; `Replace(start, end, const TextRope &) ->
  std::expected<TextRope, NoMemory>`; `Slice(start, end)`; `ForEachChunk(start,
  end, visit)`; `ParagraphStart(index)`, `ParagraphOf(byte)` by the
  summaries; `operator==`, skipping shared nodes; `FromMapping(keeper,
  bytes)`, the keeper a `std::shared_ptr<const void>` holding the mapping
  alive, which each side's `sys/` edge makes from `shared/sealed.h`'s
  `Mapping`, and `FromBytes(bytes)`; every allocation through a
  `RopeAllocator` (`Allocate(bytes) -> pointer or null`) it is given.
  `limits.h`: Limits' new rows.
  `rules.h`: a `text-area`'s parent rules are a field's; 4 per window.
  Roles gain `text-area`. `kept_messages.h`: `open` with its path, 8 in
  order, a ninth dropped.
- **Entry points:** as now, `text_rope.h`, and `text_check.h`, whose
  `IsText(chunks)` is valid UTF-8 and no NUL (Approach).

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
    paragraphs and spans by start byte, each span with its anchors
    (Approach) (bounded: the shown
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
    each giving an `AreaChange {start, end, TextRope inserted, TextRope
    text}` (`text` the whole text after the edit) or none;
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
  - `worker_output`: `MapAreaText(Memfd &&) -> std::expected<MappedText
    {std::shared_ptr<const void> keeper, std::string_view bytes},
    std::string>` (`MapSealed`, the write seal required, never copied) and
    `SealAreaText(const TextRope &) -> std::expected<Memfd, int>` (an
    `errno`, as `SealText` gives), both implemented in `sys/output.cc`, as
    `MapPixels` is; and a `ToApp` overload taking a message's `Out` form,
    which borrows its descriptors, as a worker-to-app message holding a
    memfd is move-only in its receive form `FromWorker`.
  - `scene_tree`: the `text-area` kind, its own `AreaProps` alternative in
    `Props` (the rope, the serial and any pending set; the look fields it
    repeats from `FieldProps`: `container`, `font`, `colour`, `enabled`), `set-text-area`; the one owner
    of each area's rope, which `Text(window, node) -> const TextRope &`
    gives the layout and editor. `Worker::OnScene` maps a `set-area-text`'s
    memfd through `MapAreaText` and gives `scene_tree` the `MappedText`,
    which checks `IsText` on its bytes (else a protocol error) and its
    `seen` against the serial on arrival (newer is a protocol error), and
    keeps it as the pending tree's pending set. At commit it decides the
    set against the serial as it then stands (R10): equal, the rope from
    `FromMapping` replaces the text and `area-set` is sent; older, an edit
    having come between, `area-refused` `stale`. `ApplyAreaEdit(window,
    node, change.text) -> serial` changes the committed text and the pending
    tree's (they share the rope), never a pending set.
  - `layout`, `frame`, `scene_draw`: an area's box as a field's; its shown
    lines, selection, caret and bar from `AreaLayout`.
  - `window_scene`: owns each area's `AreaLayout`, `AreaEditor` and
    `Scroller`, applies `AreaEdit`s, calls `Scroller::Shift` with
    `AreaLayout`'s height changes, and drops them with the node.
  - `area_edits` (new, pure): `AreaEdits`, one per area in `AppOutbox`:
    `Add(serial, AreaChange, text after)`, `Barrier()` at another kept
    message, `Take()`; coalescing a group's changes by R9 (Approach),
    holding `AreaChange`s, never protocol messages.
  - `app_outbox`: one queue in the order kept, whose entries are kept
    messages (`picked`, `open`, `quit` and the rest, `open`s bounded by
    `KeptMessages`), each area's newest answer, and each area's current
    `AreaEdits` group; keeping any other message calls `Barrier()` on
    every area's `AreaEdits`, so a later edit starts a new group behind
    it, and `OnWritable` sends the queue front to back, so no kept message
    passes an edit kept before it (R9, R24). The send step makes each
    `area-edited`, its text inline up to 8,192 bytes, else in a memfd from
    `WorkerOutput::SealAreaText`, sent by the `Out`-form `ToApp` and its
    memfd closed after the send whether taken or not; a refused send keeps
    the `AreaChange`, never the memfd. A failed seal, whatever its
    `errno`, stops the flush with that change at the queue's front, stops
    asking for room and arms a retry deadline through the worker's
    `NextDeadline`, 100 ms after the first failure and doubling to at most
    1 s, so the worker neither spins nor waits for room that has come.
  - `app_role`: `open-document` from any app but the desktop (R14's path
    rules, else a protocol error); `raise-window` from any app.
  - `worker`: sends `open-document` and `raise-window` to the core; hands
    `open` to the outbox, holding at most 8 that come before the first
    `environment`, a ninth dropped (R15); `environment`'s `opening`
    (Approach).
- **Entry points:** as now: each header in `<W>/core/`, by `core/<name>.h`.

### Display core: `<C>/core/`

- **Job:** R13, R14 to R16's core side; its Messages row.
- **Interface:** `manifest`: `opens`, `text` only, else `invalid opens`;
  `found_apps`: `FoundApp` gains `opens_text`; `app_model`: `Opener() ->
  index or none`, the first in dock order; `app_sessions`:
  `OpenDocument(path, now)` (running: `SendToApp(open)`; not: `Activate`,
  the `open` kept until its worker's channel, `start`'s `opening` set;
  pending: kept; at most 8 kept per app in order, a ninth dropped (R15);
  a start that fails, in `OnBundleReply` or by `Activate`'s `kAtLimit`,
  drops its kept `open`s, so a later start isn't `opening`; none:
  `Print`, the path escaped as Messages says),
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
    `ForEachChunk(visit)`, calling `visit(std::string_view)` for each
    chunk in order, the views living as long as any handle to the text,
    `Copy(begin, end) -> std::expected<std::string, Error>`, `operator==`.
    `text_area.h` (new): `TextArea(Application &)` as Toolkit API (its
    `TextMemory` seals sets), `SetText(std::string_view) ->
    std::expected<AreaText, Error>`, `Text() -> const AreaText &`,
    `OnEdited(handler(start, end, const AreaText &inserted))`,
    `OnRefused(handler(AreaRefusal))`. `Application`: `OnOpen`,
    `StartedToOpen`, `OpenDocument`; `Window::Raise`; `error.h` gains
    `kTextInvalid`, `kNoMemory`, `kPathInvalid`; `types.h` gains
    `AreaRefusal` and `Environment::opening`.
  - `core/area_copy` (new): `AreaCopy`, one per area: the copy, the last
    applied serial, the outstanding and waiting sets; `Apply(area-edited)
    -> std::expected<…, NoMemory>`, its `text-memfd` mapped through
    `TextMemory::Map` into `FromMapping`, `Answered(set or refused)`,
    `Replay()` (R12's new session: the current copy, never the last
    `SetText`'s, sent with `seen` 0; the applied serial reset to 0; the
    replayed set made the outstanding one, any waiting set kept to follow
    its answer).
  - `core/dispatch`: `area-edited`, `area-set`, `area-refused` and `open`
    to their events; `ToolkitCore` ends `Run` with `out of memory` when
    `Apply` can't hold, and keeps up to 8 `open`s until `OnOpen` is set, a
    ninth dropped.
  - `core/ports.h`: `TextMemory` (`Seal(text)` and `Map(memfd)`), which
    `sys/` implements over `shared/sealed.h`.
- **Entry points:** as now, and the two new public headers.

### Files: `<F>/`

- **Job:** R17.
- **Interface:**
  - `browse/` (moved from `core/` and `sys/`, a set of objects each
    program links from Files' work folder): `core/`'s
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
- **Interface:** `files-browse` objects Files and Text Editor each link from Files'
  work folder; Text Editor linked to the toolkit's bundle folder, its stamp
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

- **App to worker:** `set-area-text`'s memfd becomes a `MappedText`
  (keeper and bytes, standard types) in `WorkerOutput::MapAreaText` in
  `sys/output.cc`, then a `TextRope` in `scene_tree` once `IsText`; an
  `AreaChange` leaves `AppOutbox`'s send step as the protocol message, a
  long text's memfd sealed by `WorkerOutput::SealAreaText`.
- **Worker to toolkit:** `area-edited` becomes `AreaCopy`'s rope change in
  `core/dispatch`, a `text-memfd` mapped by `TextMemory::Map`; apps see
  `AreaText`, never a `scene::` type.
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
  `AppOutbox` (sent, or kept in `AreaEdits` in the outbox's one queue) →
  the toolkit's `Dispatch` →
  `AreaCopy::Apply` → `OnEdited` → `document_model` → `EditorState::Edited`
  and the title. `WindowScene` reads the current rope from `SceneTrees`
  for each `AreaEditor` and `AreaLayout` call.
- **Setting** (R10, R12, R22): `SetText` → `TextMemory::Seal` →
  `set-area-text` in the window's transaction → `WorkerOutput::MapAreaText`
  → `scene_tree` checks `IsText` and keeps the pending set → at commit,
  `seen` against the serial then → the rope over the mapping, `AreaLayout`
  and `AreaEditor` reset from that decision, not by comparing texts →
  `area-set` → `AreaCopy::Answered` → `Text()`.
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
  and serial (its pending and committed trees share the root) and each
  pending set, which no edit writes over and which is decided against the
  serial only at its commit, so an edit between a set's arrival and its
  commit makes it `stale` (R10);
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
  is `area-refused` `memory`; an edit it can't hold changes nothing; an
  `area-edited` whose memfd it can't seal waits at the outbox's front and
  is retried at its deadline (`app_outbox`).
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
    `IsText` on every path the machine can run, the scalar one always,
    against a reference), the new limits and rules.
  - `worker-core`: `AreaLayout` (estimates, a long paragraph's anchors
    the same whatever was laid or dropped before, runs of over 64 spaces
    after a `(` and of regional indicators across a grid point, a paragraph
    whose opportunities lie over 16 KiB apart, an edit relaying its
    span and those after it shown, `Shift` keeping the shown text, a
    trailing line break's empty paragraph), `AreaEditor` and
    `text_keys` (every row of Text keys and Area keys, R6's counts and
    50 ms against a fake clock, R8's merge and 100 steps), `field_editor`
    (R42, R44), `interaction` (Ctrl to the app, Enter and Tab),
    `scene_tree` (R10's cases, mapped and refused, an edit between a set
    and its commit making it `stale`, a set of the text already held
    still resetting), `AreaEdits` (R9's coalescing, a group per barrier,
    the 64 KiB), `app_outbox` (a `picked` kept after edits sent after
    them, a long insertion's memfd made at send, a seal failing with the
    connection writable then succeeding at its deadline, neither spinning
    nor stalling), `app_role`.
  - `worker-sys`: `MapAreaText` on a sealed sparse memfd declaring 16 GiB
    maps it without copying, and `IsText` refuses it at its first hole.
  - `worker-render`: `text area` (Reference cases).
  - `display-core`: `manifest`, `app_model::Opener`, `app_sessions` (each
    R14 case, R15's eighth and ninth kept for a pending start, a failed
    start and an at-limit start each dropping its `open`s, a path with a
    newline escaped), `workers` (`open-document` with a relative path, a 4,096-byte
    path and from the desktop's worker each a protocol error).
  - `toolkit-core`, `toolkit-api`: `AreaCopy` and R12 against a fake
    worker, a failing allocation ending `Run`, an edited area across a new
    session, `OnOpen`'s early opens and the ninth dropped,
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
  headers alone, but for the compiler's own `arm_neon.h`, `tmmintrin.h`
  and `cpuid.h` in `text_check.cc`.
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
  Now: files-app Boundary rules: `app-include` also lets Files' `core/`
  name `browse/core/`'s entry headers and Files' `sys/` the same and
  `browse/sys/folders.h`; main.cc names `browse/sys/pins_config.h`;
  `cxx-system-include` also allows system headers in `<F>/sys/`.
  Now: pinned-folders R39: main.cc names `browse/sys/pinned_places_store.h`.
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
| 2026-12-07 | Schemas, Approach | `area-edited` has no `text-memfd`; the optional memfd stays for `set-area-text`; an insertion over 8,192 bytes is a run of edits | spike: `AppOutbox` keeps copies of `FromWorker`, which can't hold a `Memfd` |
| 2026-12-07 | Scene worker core | The spike lays a text area out whole through `TextLayouter` and finds an edit's range by comparing old and new text; spans, `AreaLayout` and `AreaEditor` as designed are not built | spike scope; see the spike report |
| 2026-12-07 | Approach, Schemas, Scene worker core (`area_edits`, `app_outbox`, `worker_output`), Toolkit, Boundary types | Reverts the 2026-12-07 Schemas row on `area-edited`: `text-memfd` restored, made by the outbox's send step through `WorkerOutput::SealAreaText`; `AreaEdits` keeps `AreaChange`s; unattended decision recorded | spike-1 project-docs-reviewer 1, spec-reviewer 1, architecture-reviewer 4, 5, performance-reviewer 7 |
| 2026-12-07 | Approach, Scene rules | Unattended decision: `TextRope` stays ADR 0011's tree, a pointer to a shared root, summing bytes and breaks; the flat table not chosen | spike-1 architecture-reviewer 2, performance-reviewer 6 |
| 2026-12-07 | Approach, `area_layout`, Testing | Spans run anchor to anchor, a pure function of the text; an area has `Breaks() + 1` paragraphs | spike-1 architecture-reviewer 1, 9, spec-reviewer 4 |
| 2026-12-07 | Scene worker core (`worker_output`, `scene_tree`), Boundary types, Flows | The memfd is mapped by `WorkerOutput::MapAreaText` in `sys/`; `text-area` has its own `AreaProps`; a set is decided at commit and no edit writes over it | spike-1 architecture-reviewer 3, 7, bug-reviewer 1 |
| 2026-12-07 | Scene worker core (`app_outbox`), State and concurrency, Testing | One queue for kept messages and area edit groups, flushed in order | spike-1 bug-reviewer 2 |
| 2026-12-07 | Toolkit | `AreaCopy::Replay` sends the current copy with `seen` 0 and resets its sets; `AreaText::ForEachChunk`; `TextArea(Application &)`; 8 early `open`s | spike-1 bug-reviewer 3, architecture-reviewer 8, spec-reviewer 3, resource-leak-reviewer 2, 8 |
| 2026-12-07 | Display core, Approach | A failed or at-limit start drops its kept `open`s; a stopped opener is started, never activated; the `no app opens` path escaped | spike-1 bug-reviewer 4, architecture-reviewer 6, security-reviewer 2 |
| 2026-12-07 | Scene worker core (`worker`) | At most 8 `open`s held before the first `environment` | spike-1 resource-leak-reviewer 5 |
| 2026-12-07 | Approach (`IsText`), Testing | `IsText` checks ASCII 16 bytes at a time, once per side; a sparse memfd test | spike-1 performance-reviewer 3, security-reviewer 1 |
| 2026-12-07 | Approach (Kept edits in groups, One set outstanding per area) | An area's newest kept answer takes its place in the outbox's one queue and is a barrier like any other kept message; `area-set` and `area-refused` named among the barriers | design-3 architecture-reviewer 1 |
| 2026-12-07 | ADR 0011 | Its opening says what R45 now says: only shown and edited paragraphs laid out, finding a place at most logarithmic | spec-5 spec-reviewer 1 |
| 2026-12-07 | Approach (`IsText`, `area-edited`'s memfd) | Spike fix run: the ASCII path alone took 75 to 79 ms of the 100 ms first frame on text with a non-ASCII character every 40 bytes, so a lookup validator (NEON in the spike) takes the other sequences, 29 to 36 ms; a rejected send on the SOCK_SEQPACKET connection leaves its descriptor with the sender and delivers nothing, so no partly written message exists; a worker-to-app message holding a memfd is sent as its `Out` form borrowed from the outbox's fresh memfd, and its receive form is move-only, so `ToApp` needs an overload for it, never a copy in the outbox | spike fix run |
| 2026-12-07 | Approach (spans), Testing | Anchors found as the spec now defines them, scanning on to the paragraph's end when none comes sooner; the span holding a byte found by walking back grid point by grid point, each step scanning only its own 8 KiB; tests of long space and regional indicator runs and of opportunities over 16 KiB apart | spike-2 bug-reviewer 1, 4, spec-reviewer 4 |
| 2026-12-07 | Scene worker core (`worker_output`, `app_outbox`), Errors, Testing | `SealAreaText` gives an `errno`; the `Out`-form `ToApp` overload in the interface; a failed seal stops the flush and is retried at a deadline from 100 ms doubling to 1 s, never by waiting for room | spike-2 bug-reviewer 2, architecture-reviewer 1, 2, spec-reviewer 2, 3 |
| 2026-12-07 | Approach (`IsText`), Testing, Boundary rules (`scene-include`) | Unattended decision: the x86-64 image, built for the SSE2 baseline, gets an SSSE3 `pshufb` validator chosen at run time by CPUID, else the scalar path; every path tested against a reference, and Q3's first frame timed on the scalar path too; `text_rope.cc` may include the compiler's intrinsic headers. Not chosen: saying the shipped image takes the scalar path, which leaves Q3 measured only on the host's NEON path; raising the image's CPU baseline, which reaches every program | spike-2 spec-reviewer 5, performance-reviewer 1, bug-reviewer 3: the image is built for x86-64, so the NEON path never ships |
| 2026-12-07 | Documents | A row in toolkit-demo's design change log records `scene-include`'s intrinsic headers in `text_rope.cc` | design-5 project-docs-reviewer 1 |
| 2026-12-08 | Interface, Boundary rules, Build | Departures the build made, recorded: (1) `AreaChange` also holds `text`, the whole text after the edit, and `SceneTrees::ApplyAreaEdit` takes that rope, so a kept edit can be coalesced without the trees; (2) `AreaProps` repeats `container`, `font`, `colour` and `enabled` of `FieldProps` rather than factoring a shared look struct; (3) `IsText` lives in `scene/text_check.h` and `.cc`, the one file `scene-include` lets name the intrinsic headers, and `text_rope.h` is no longer its entry point; (4) Text Editor's `core/` names Files' `browse/core/listing.h` under `app-include`; (5) `browse/` is not a static archive: Files and Text Editor each link its objects from Files' work folder. Not chosen: changing the code to the design, which adds a copy of the text or an archive step for no behaviour | rebuild-1 architecture-reviewer 1 |
| 2026-12-08 | Documents | The demo's and the desktop's pages say Ctrl edits no text, and the README's File menu lists what it holds | rebuild-1 project-docs-reviewer 1, 3 |
| 2026-12-13 | Kind of software | Paths moved by source-layout. | source-layout R14. |
| 2026-12-14 | Boundary rules | `Now: files-app` lines for `app-include` and `cxx-system-include`: widened to Files' `core/` and `sys/` and the folder list's `places.h`, `path_bar.h` and `pins_config.h` | files-app R33. |
| 2026-12-15 | Files (Entry points) | Files' `browse/` entry headers are also the entry points of Spreadsheet's `file_chooser` and its tests, compiled into Spreadsheet as into Text Editor; Text Editor's code is unchanged | spreadsheet R53, batch 5 |
| 2026-12-21 | Boundary rules | `Now:` line for pinned-folders R39: main.cc names `browse/sys/pinned_places_store.h` | pinned-folders build 3 (R47) |
| 2026-12-22 | Files, Boundary rules | `Now: file-libraries R8, R9`: Files' `browse/` is the file-chooser library; Text Editor includes its entry headers, hands it its `PinStore`, and compiles no Files source. | file-libraries build batch 4 |
