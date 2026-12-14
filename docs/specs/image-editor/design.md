# Design: image-editor

## Kind of software

Kinds and conventions as in text-editor's design (stamps, digests,
`<bundle>-<layer>` test kinds, `check-lines.sh` rules, Mull, fuzz), which
this design extends:

- **OS components** (the OS components guide): the scene worker stays a
  pure core with thin edges and one single-threaded loop; the display core
  is unchanged.
- **A system library** (the Libraries guide): the toolkit's additions,
  behind its public headers and export list.
- **Image Editor,** under the Desktop applications guide: a pure core (the
  canvas, tools, undo), a view model per document, views over the toolkit,
  and the document handling internal code it shares with Text Editor.
- **Vendored C libraries:** libpng and zlib, built from pristine release
  sources by the Makefile's own rules, as SheenBidi is.
- **Build tooling and tests:** the Makefile, protogen, the gates, the
  audit's measurement and the smoke test.

`<D>` is `src/services/org.solibre.display`; `<W>` its
`display-worker/`; `<K>` is `src/libraries/org.solibre.toolkit`; `<F>` is
`src/applications/org.solibre.files`; `<TE>` is
`src/applications/org.solibre.text-editor`; `<IE>` is
`src/applications/org.solibre.image-editor`; `<P>` and `<Z>` are
`src/libraries/org.libpng` and `src/libraries/net.zlib`; `<DOC>` is
`src/internal/org.solibre.documents`, whose headers are named
`documents/…`, as `org.solibre.service-kit`'s are `kit/…`.

## Approach

**The canvas on screen** is a grid of 256 × 256-pixel `surface` pieces
(edge pieces smaller) in one box as large as the zoomed canvas, which is the
scroll view's content; a `PointerArea` over the whole box takes the
drags ([0017](../../adr/0017-a-canvas-is-shown-as-pieces-the-app-composites.md)).
Each piece is sized at the zoom and scaled nearest-neighbor by the renderer,
which already samples the floor of each place (R20). The app composites
each piece over the checkerboard and sends it opaque; a change resends only
the pieces holding its rectangle, and a zoom change resends all. `app`
version 6 lets a node's place and sizes reach 32,768 units, which a
4,096-pixel canvas at 800% needs; surfaces keep their 2,048-pixel limit.

**The canvas in memory** is in the same pieces, straight RGBA, so a piece
is one contiguous block. Every pixel block (canvas pieces, a drag's backup,
undo steps, a decoded row) is allocated through a `PixelAllocator` port,
so failing allocations are tested and a canvas that won't fit is No memory
for New or No memory, never an abort under `-fno-exceptions`.

**Drags.** A `Drag` holds the tool, its colors and settings as they were at
the press (R32), and backs up each piece the first time it touches it. A
stroke keeps, per backed-up pixel, the highest coverage so far, and each
motion sets a pixel from its backed-up value at that coverage, so a stroke
lays its color down once (spec's Stroke coverage). A shape restores its
last outline from the backup and draws the new one each motion (R27). At
the release, the backup is compared with the canvas to find the smallest
rectangle of changed pixels, which becomes the undo step, or none.

**Undo** keeps steps of a rectangle's pixels before and after, counted
against 100 steps and 256 MiB (R33); the saved position is a step serial,
so Edited is the position's serial differing from the saved one, or the
saved step dropped.

**PNG** goes through a small C codec, `<IE>/png/`, the only code that names
`png.h` ([0018](../../adr/0018-image-editor-decodes-png-with-a-private-libpng.md)).
libpng reports errors by `longjmp`, which mustn't cross C++ frames
under `-fno-exceptions`, so the `setjmp` and every libpng call sit in C
functions whose callbacks into C++ (rows, allocation) return normally and
are never on the stack when libpng jumps. Decoding uses libpng's low-level
API: `png_read_info`, the size limit checked from `IHDR` before any pixel
is decoded (R37), then `png_set_expand` (palette, low-bit gray, `tRNS` to
alpha), `png_set_scale_16` (16 to 8 bits as R38's rounding), `png_set_gray_to_rgb`,
`png_set_add_alpha(0xff)` and `png_set_interlace_handling`, reading row by
row into the canvas through callbacks. libpng's own width and height
limits are raised to its maximum, so only the size limit makes Too large.
Encoding writes `IHDR`, the rows and `IEND` only (R36) into a growing
buffer, which `documents/`' save writes atomically.

**Document handling.** R35 makes Image Editor's documents behave as Text
Editor's, so Text Editor's document state, Save and Open windows, alerts,
File menu, file access and the driver over them move to internal code,
`<DOC>`, compiled into both apps (ADR 0015). The driver, a
`DocumentSession`, owns the `DocumentState`, applies its effects, shows the
dialogs and alerts, builds the File menu and takes the application's
`quit`, `reopen` and `open` hooks. Each app gives it a `DocumentKind` port
for what depends on the document's kind: read a path into an `OpenResult`
and keep what it decoded, show, raise, retitle and close a document
window, write a document, end a document's drag before a document command,
and word a `kUnreadable` reason. One alert table words every alert, with
the app's title. What was text-specific stays in Text Editor: the line
ending moves to its `document_model`, and Not text becomes its
`kUnreadable` reason.

**Commands during a drag** (R22). Save, Save As…, Close Window, the close
button, Super+W and a quit reach `DocumentSession` first, which calls
`DocumentKind::EndDrag` on the document each acts on (every document, for
a quit) before passing the command to `DocumentState`. Image Editor's
`EndDrag` ends the drag as its release would and returns the document's
Edited, which the session applies itself before `DocumentState` decides,
so the drag's step is counted; when the drag is taken back (R50) it
returns No memory for drawing's text too, which the session shows through
`Notice` before passing the command on.

Decisions the brief left to the design:

- **libpng's low-level API.** Not chosen: the simplified API, which
  converts 16-bit samples as linear light to sRGB and applies `gAMA`,
  against R38, and needs `setjmp`, gamma and every transform built in.
- **16 bits scaled, not stripped:** `READ_16BIT` and `READ_SCALE_16_TO_8`
  on, `READ_STRIP_16_TO_8` off, so v becomes round(v × 255 / 65535) (R38).
  Not chosen: keeping 16 bits, which the 8-bit canvas can't hold.
- **zlib built solo:** its nine core files with `Z_SOLO` defined, giving
  `inflate`, `deflate`, `crc32` and `adler32` alone; libpng always gives
  zlib its own allocator, which solo needs. Not chosen: the full library,
  which adds the `gz*` file functions, where 1.4's own CVE fixes were, for
  nothing.
- **libpng cut down:** a project `.dfa` in `<P>`, given as `DFA_XTRA` to
  libpng's own `scripts/pnglibconf.mak`, starts from `everything = off`
  and turns on only what the codec calls: sequential read, the read
  transforms above, `READ_tRNS`, write, `SETJMP`,
  `USER_MEM`, `USER_LIMITS` and `SET_USER_LIMITS`. Text, ICC, time,
  progressive read, the simplified API and stdio are off, so ancillary
  chunks are skipped unread (R38). Interlaced reading comes with `READ`,
  so the `.dfa` must not set `READ_INTERLACING`; with `INFO_IMAGE` and
  `EASY_ACCESS` off, the codec uses `png_get_IHDR` and row calls.
  `pnglibconf.mak` runs out of tree with `CPPFLAGS=-I<zlib's sources>`,
  or a system `zlib.h` gives the wrong `PNG_ZLIB_VERNUM`. INSTALL's warning against cut-down
  shared builds is about other programs linking a standard libpng16; this
  one is private to Image Editor (R40). Not chosen: the default
  configuration, which decompresses `iCCP`, `zTXt` and `iTXt` from files
  the user opens.
- **Own build rules for both,** as SheenBidi's: zlib's configure has no
  `install-strip` and its options aren't autoconf's, and libpng's
  `DFA_XTRA` is a make variable `CONFIGURE_SCRIPT` can't pass. Hardware
  optimizations are off (`PNG_INTEL_SSE_OPT=0`, `PNG_ARM_NEON_OPT=0`) so
  the native test builds and the image run the same code. libpng's
  export list is made as its `Makefile.am` makes `libpng.vers`, from
  `scripts/vers.c` through the preprocessor with the generated
  `pnglibconf.h`; zlib links `zlib.map`, which the project's linker, GNU
  ld, takes without `--undefined-version` though solo leaves the map's
  `gz*` names out.

Unattended decisions, each with what wasn't chosen:

- **Canvas pieces and 32,768-unit nodes** (ADR 0017). Not chosen: one surface; the
  app drawing only the shown part with its own scroll bars; capping the
  zoom.
- **Zoom keeps the center through the scroll view.** The app never knows
  the scroll offset, so `set-scroll` gains `keep-center`: at a commit that
  changes the content's size, the worker scales each axis's offset so the
  content's point at the view's center stays there, clamped (R21);
  `ScrollView::SetKeepsCenter(bool)` sets it. The spec's App interface and
  Toolkit API now say so. Not chosen: a message giving the app the offset
  and a `ScrollTo`, two messages and a race with scrolling while the app
  hangs.
- **Document handling as internal code,** `<DOC>`, namespace
  `solibre::documents` (ADR 0003, ADR 0015), compiled into both apps; spec
  Scope, R16 and R44 now say so. Not chosen: a folder in Text Editor's
  source beside Files' `browse/`, which predates ADR 0015; a copy in Image
  Editor, the same rules twice, which jscpd refuses; a new library bundle,
  which adds an edition entry and docs for two users. Files' `browse/`
  stays where it is, outside this task.
- **`ColorPicker::Of(application)`** gives the app's one picker, kept in an
  opaque `detail::` slot of `Application`'s `Impl`, so `application.h`
  names no widget; spec's Toolkit API now says so. Not chosen:
  `Application::Picker()`, which points the base class at a widget built
  on it.
- **`worker` version 6 changes no message:** the core sends what it
  sent, the core's window grab already carries any button's drag, and
  Shift is tracked from keys; the number moves with `app`'s, as the spec's
  Scope names it. Not chosen: staying at 5, which changes the spec's Scope
  and Q2.
- **The palette's swatches share one `PointerArea`** over the grid, a
  click being a press and release on the same swatch; this gives the
  right button R11 needs, which a button's `clicked` lacks. Not chosen: a
  button per swatch, left button only.
- **A codec in C,** `<IE>/png/`, for `setjmp` (ADR 0018).

## Components

### Documents

- **Job:** R1, R44, R46.
- **Interface:** gui.md (R1, the first commit); the README;
  `<IE>/docs/`; the toolkit's and display's pages; Text Editor's
  explanation page (the `<DOC>` internal code it now uses);
  `docs/README.md`, its Decisions list gaining 0017 and 0018;
  `GLOSSARY.md` (done with the spec); each earlier spec's
  `Now: image-editor R<n>` lines and change log rows, in the commit of the
  part each describes. Besides R44's list, the design adds: toolkit-demo's
  Scene nodes and its Widget sizes (lengths to 32,768 units, ADR 0017,
  `Now: image-editor` Scene nodes); text-editor R18 (`Now: image-editor
  R16`: `<DOC>`); a row in text-editor's design change log for `<DOC>`
  and the `app-include` rule.

### Schemas and generator: `<D>/protocol/`, `tools/protogen/`

- **Job:** the App interface's wire.
- **Interface:** `app.kdl` version 6: `node-kind` `slider`; `item`'s
  `x`, `y`, `width`, `height`, `min-` and `max-` sizes to 32,768;
  `set-region`'s `track`; `set-scroll`'s `keep-center`; `pointer` (`x`,
  `y` `i32` −1,048,576 to 1,048,576, which `PointerDrag` clamps to),
  `set-slider` (`min`, `max`, `value` `i32` −32,768 to 32,767, `enabled`,
  `seen`) and `slid` as the spec's App interface. `worker.kdl` version 6,
  its messages unchanged.

### Scene rules: `<D>/scene/`

- **Job:** the `slider` kind's tree rules, limits and roles.
- **Interface:** `limits.h`: `kMaxSliders` 32, `kMaxKeptMotions` 1,024,
  `kMaxLengthUnits` 32,768; `rules.h`: a slider's parent rules are a
  field's, a 33rd slider in a window a protocol error; roles gain
  `slider`, `color-well` and `swatch`.
- **Entry points:** as now.

### Scene worker core: `<W>/core/`

- **Job:** R2 to R7.
- **Interface:**
  - `scene_tree`: the `slider` kind with its own `SliderProps` (range,
    value, serial, `enabled`) and `set-slider` by R5; a region's `track`;
    a scroll's `keep-center`.
  - `slider_track` (new, pure): the value under a place (R4's formula),
    keys to values, the knob's place.
  - `pointer_drag` (new, pure): `PointerDrag`, the window's one tracked
    drag: `Press(node, button, place, shift)`, `Motion`, `Release`, giving
    the `pointer` messages R2 allows, nothing for another button.
  - `interaction`: a left or right press on a tracked region starts a
    `PointerDrag`; motions and the release go to it wherever the pointer
    is; a press on an enabled slider sets and drags its value; a focused
    slider takes R4's keys; Shift with a wheel and no `dx` scrolls across
    (R6); the `slider` kind's states as a control's.
  - `scroller`: one per axis per scroll node, the across one new.
  - `layout`: a slider's `auto` 160 × 24; a scroll's content as wide as
    its own width when that is wider than the node; bars along the right
    and bottom, each stopping short of the corner square (R6).
  - `window_scene`: owns each scroll's two `Scroller`s; at a commit that
    changes a `keep-center` scroll's content size, scales its offsets.
  - `frame`, `scene_draw`: the slider's track, fill, knob and focus ring
    (Theme additions); the across bar; the corner square in the node's
    fill.
  - `app_outbox`: a drag's kept `motion`s, at most `kMaxKeptMotions`, the
    next replacing the newest kept; `press` and `release` always kept;
    the newest `slid` per slider (R3, R4); a window's kept `pointer`s
    dropped at its destruction.
- **Entry points:** as now: each header in `<W>/core/`, by
  `core/<name>.h`.

### Drawing and theme: `<D>/drawing/`, `<D>/themes/solibre.kdl`

- **Job:** R42.
- **Interface:** `theme`'s required roles gain Theme additions;
  `solibre.kdl` defines them.

### Toolkit: `<K>/`

- **Job:** R8 to R15; the Toolkit API's additions.
- **Depends on:** as now.
- **Interface:**
  - Public (new headers): `color.h` (`Color`: `Parse`, `Hex`, `==`);
    `pointer_area.h` (`PointerArea`, `PointerEvent`, `PointerButton`);
    `slider.h` (`Slider`, made by `Slider::Make`); `color_well.h` (`ColorWell(Application &)`);
    `palette.h` (`Palette`, `DefaultColors()`); `color_picker.h`
    (`ColorPicker`: `Of(Application &) -> ColorPicker &`, `IsShown`,
    `Close`, `ActiveWell`). Changed: `scroll_view.h` (`SetKeepsCenter`),
    `widget.h` (lengths to 32,768 units), `error.h` (`kColorInvalid`,
    `kTooManySliders`); `application.h` unchanged. All in `toolkit.map`.
  - `core/color_model` (new, pure): `PickerColor`, the picker's R, G, B
    with its own H, S, V by R14's rules: `SetRgb`, `SetHsv`, the
    hue/saturation at an area's place, and the area's pixels at a scale.
  - `core/palette_layout` (new, pure): a swatch's index at a place in the
    palette, or none in a gap.
  - `core/node_state`, `core/dispatch`, `core/window_model`: the
    `slider` kind (`slid` followed as `flipped`, R8), a region's `track`,
    `pointer` to the node's `OnPointer`, the 32-sliders count, a scroll's
    `keep-center`.
  - `api/`: `ColorWell` a button holding the inner color box, role
    `color-well`; `Palette` a grid of swatch boxes under one
    `PointerArea`; `ColorPicker` the Colors window, made by
    `ColorPicker::Of` at its first call and kept in `Application`'s
    `Impl` through an opaque `detail::` slot, destroyed before the
    connection closes, owning a `Palette`, a
    hue/saturation `Image` with its ring and `PointerArea`, six `Slider`s
    and the hex `TextField`; it holds the active well, which a
    `ColorWell`'s destructor clears (R15).
- **Entry points:** as now, and the six new public headers.

### Document handling: `<DOC>/`

- **Job:** text-editor R19 to R28's document handling, for both apps
  (R35, R39), and R22's order for document commands.
- **Depends on:** the toolkit's public API, Files' `browse/` entry
  headers; `sys/` on libc and `<solibre/paths.h>`.
- **Interface:** moved from Text Editor, behavior unchanged, namespace
  `solibre::documents`:
  - `document_session` (new, from `editor_main`'s File menu handlers,
    effect loop, `Carry`/`Act`, `ActOnDocument`, `DialogHandlers`,
    `ShowSave`, `ShowOpen`, `ShowAlert`, `CloseDialog`, `RaiseDialog` and
    `OnQuit`/`OnReopen`/`OnOpen` wiring): `DocumentSession(application,
    files, folders, home, icons, DocumentKind &, app title, untitled save
    name)`, the name `Untitled.txt` or `Untitled.png` (R35), which
    `DocumentState` hands to `save_name`'s `SuggestedName(path,
    untitled)` in place of its hard-coded default. `Start(opening)`
    builds the File menu, takes `quit`, `reopen` and `open`, and starts as
    R19 says; an app adds its other menus after it. At the start and on
    `reopen` the session adds the untitled document itself, never asking
    the kind (R17). `AddUntitled()` adds
    an untitled document, whose window the kind then shows through
    `Show`; `SetEdited(doc, bool)`; `Focused(doc)`; `FocusedDocument() ->
    std::optional<DocId>`, the one record of focus, which the kind reads
    rather than keeping its own; `Notice(message)`, an OK alert titled
    with the app's title that changes no document (`AlertKind::kNotice`).
    A document window
    tells the session through the `DocumentEvents` `Show` is given
    (`close_asked`, `focused`, `edited`, `refused`, and `notice`, a
    `std::function<void(const std::string &message)>`), so the kind
    holds no pointer to the session. `document_session.h` names only the
    toolkit's public headers, `browse/` core entry headers and
    `documents/core/document_ports.h`: the state and views sit behind a
    pimpl. The `DocumentKind` port, which each app
    implements: `Read(path) -> OpenResult`, keeping what it decoded;
    `Show(doc, title, untitled, DocumentEvents) -> Shown` (`kOpened`,
    `kNoMemory`, `kRefused`); `Raise`, `Retitle` and `Close` a document
    window; `Write(doc) -> std::expected<ByteChunks, WriteFailure>`
    (`kNoMemory`, `kGone`) with `Saved(doc)` once the session wrote them;
    `EndDrag(doc) -> DragEnded {std::optional<bool> edited,
    std::optional<std::string> notice}`, the document's Edited when the
    drag changed it and the notice's text when it was taken back (R50),
    which the session applies with `SetEdited` and shows with `Notice`
    itself, so the port never calls back into the session during a command;
    `New() -> bool`, asked only by File ▸ New: true for Text Editor, whose
    untitled window the session adds at once, false for Image Editor,
    which shows its New Image window and calls `AddUntitled` once Create
    has made the canvas;
    `Quitting()`, at a quit before any alert; `Settled()`, once a
    command's effects are all carried out, which frees what `Read` kept;
    `UnreadableText(reason) -> std::string`, the clause that follows
    "can't be opened because" (Text Editor's `it isn't UTF-8 text`).
  - `core/document_state`: `DocumentState`, Text Editor's `EditorState`
    less the text: `Document` loses `ending`; `ReadDone(path, OpenResult)`,
    `OpenResult` a `std::variant<Opened {FileId}, ReadFailure, Unreadable
    {int reason}>`; `AlertKind::kUnreadable` with its reason;
    `AlertKind::kNotice` with the kind's message, OK only, carried in the
    `ShowAlert` effect's own `message` field, never `name`;
    `Refused(doc)`, Text Editor's `TextRefused`. `titles`, `save_name`,
    `alert_texts` (`AlertTextOf(const ShowAlert &, title, unreadable
    clause)`, each kind reading only its own fields of the effect,
    `kNotice` its `message`, so nothing is passed by position:
    every alert's words, titled with the app's title, the `kUnreadable`
    clause from the port) and `document_ports.h` (`DocId`, `FileId`,
    `ReadFailure`, `FileBytes`, `ByteChunks`, `DocumentFiles` whose `Save`
    takes byte chunks, `OpenResult`). `core/` also names Files' `browse/`
    core entry headers, which are pure, as Text Editor's core did.
  - Views behind the session: `file_dialog` (Save and Open windows),
    `alert_window` (`Open(AlertText {title, message, buttons})`),
    `file_menu` (the File menu and its states).
  - `sys/document_files`: `SysDocumentFiles`, as now.
- **Entry points:** `documents/document_session.h`,
  `documents/core/document_ports.h`, and from `main.cc` and tests only
  `documents/sys/document_files.h`; `<DOC>`'s own tests also use
  `documents/core/*.h` and the view headers.

### Text Editor: `<TE>/`

- **Job:** unchanged behavior over `<DOC>`.
- **Interface:** `document_model` gains the document's `Ending`;
  `editor_main` keeps only its `DocumentKind`: reading and decoding text,
  its document windows, writing text, `EndDrag` and `Quitting` doing
  nothing, and Not text as its `kUnreadable` text.

### Image Editor core: `<IE>/core/`

- **Job:** R17, R20 to R34's rules, the size limit.
- **Depends on:** the standard library only.
- **Interface:**
  - `pixels.h`: `Rgba`, `Rgb` (opaque colors), `PixelPoint`, `PixelRect`;
    `PixelAllocator` (`Allocate(bytes) -> pointer or null`, `Free`), and
    `MallocPixels`, the one `main.cc` gives.
  - `canvas`: `Canvas::Make(width, height, Rgba, PixelAllocator &) ->
    std::expected<Canvas, NoMemory>`; `At`, `Set`; pieces of
    `kPieceSide` 256 by index; `Copy(rect)`, `Put(rect, block)`;
    `Clear(Rgba)`.
  - `raster` (pure functions): Bresenham (R24); stroke coverage of a
    pixel for a polyline and size (R25, R28); ellipse outline and fill
    coverage (R28, R29); Shift's constraints (R27).
  - `flood_fill`: R30, a scanline fill.
  - `drag`: `Drag::Begin(Tool, DrawSettings {size, filled, Rgb}, pixel,
    shift, Canvas &, PixelAllocator &)`, `Motion(pixel, shift)`, `End()`;
    each gives the `PixelRect` to redisplay or `NoMemory`, the drag then
    taken back to its press's pixels (R50); `End` gives the
    `UndoStep`, its pixels made, or none (Approach), its `NoMemory`
    included making those pixels (R50). Eyedropper gives the picked `Rgb`
    instead (R31).
  - `undo_history`: `UndoHistory`: `Push(UndoStep)` (100 steps, 256 MiB,
    oldest dropped, R33), `Undo`, `Redo` (each a rectangle to restore),
    `MarkSaved`, `Edited()`; `Clear()` when `Push` can't keep a made step
    (R33), never for a drag's `NoMemory`.
  - `image_document`: `ImageDocument`, a canvas, its undo history and the
    drag in progress: `Press`, `Motion`, `Release`, `EndDrag` (R22),
    `Undo`, `Redo`, `ClearCanvas` (R34: `NoMemory`, nothing changed, when
    it can't make its step's pixels), `Dragging()`, `Edited()`. A drag's
    `NoMemory`, at `End` too, restores the press's pixels and keeps the
    history.
  - `zoom`: the four zooms, the pointer pixel of a place (Definitions).
  - `checker`: a piece's display pixels at a zoom, each over its
    checkerboard square (R20).
  - `new_size`: a New Image field's text to a side, or none (New Image
    window's rule).
- **Entry points:** each header in `core/`.

### PNG codec: `<IE>/png/`

- **Job:** R36 to R38.
- **Depends on:** libpng's `png.h`, the C library.
- **Interface:** the module `editor_png` (not `png_…`, libpng's own
  prefix; ADR 0003), C, `extern "C"` for C++:
  `editor_png_decode(bytes, size, limits, sink)` gives `ok`, `not_png`,
  `too_large`, `damaged` or `no_memory`, calling the sink's
  `size(width, height)` once `IHDR` is within the limit, and its
  `row_get` and `row_put` for each row of each pass;
  `editor_png_encode(width, height, row_get, buffer)` gives the PNG bytes
  or `no_memory`. libpng's allocations go through the sink's allocator,
  so tests fail them.
- **Entry points:** `png/editor_png.h`.

### Image Editor views: `<IE>/`

- **Job:** R16 to R23, R32, R35, R37, R39's wiring and looks.
- **Depends on:** `core/`, `png/editor_png.h`, the toolkit's public API,
  `<DOC>`'s and `browse/`'s entry headers.
- **Interface:**
  - `document_model` (view model, one per document): the
    `ImageDocument`, the window's tool, size, Filled, zoom and the two
    colors; turns `PointerEvent`s into the document's calls by the zoom
    (R22), ignores a drag ended early or taken back (R50) until its
    release, and tells the view what to redisplay, the title's edited
    state, the menu states (R19) and No memory for drawing or for
    clearing (R34), which the view passes to `DocumentEvents::notice`,
    never `refused`.
  - `image_codec`: reads a file's bytes into a `Canvas` through the codec
    (an `OpenResult`), and a canvas into PNG chunks for
    `DocumentFiles::Save`.
  - Views: `canvas_view` (the scroll view's content box, the pieces as
    `Image`s, the `PointerArea`; `Show(zoom)`, `Refresh(rect)`),
    `tool_strip`, `color_bar` (the two `ColorWell`s, the `Palette`, the
    zoom), `document_window`, `new_image_window`, `image_menu` (Edit and
    View; File from `DocumentSession::FileMenu`).
  - `image_main`: `ImageMain`, the owner, holding as separate members
    `ImageKind`, Image Editor's `DocumentKind`, declared first, then the
    `DocumentSession` over it, then the New Image window; the start,
    `image_menu` and Create reach the session through `ImageMain`, never
    through a `DocumentKind` call, and `ImageKind` holds no pointer to the
    session: its only ways out are the open-New-Image and
    close-New-Image functions `ImageMain` gives it. `ImageKind`: `image_codec` for `Read` and
    `Write`, its document windows, `EndDrag` through
    `ImageDocument::EndDrag`, `New` calling the open-New-Image function
    and giving false; `Show` of the start's or a
    `reopen`'s untitled document makes the 800 × 600 canvas, of a New
    Image document uses the canvas Create handed it; `Quitting` calling
    the close-New-Image function and closing the picker as Escape does; the Alerts table's
    Not PNG, Too large, Damaged and No memory texts. Create, in
    `ImageMain`, makes the canvas first and, when it can't, gives the
    session's `Notice` the No memory for New text with its width and
    height; else hands the canvas to `ImageKind` and calls `AddUntitled`,
    which runs the kind's `Show` before it returns; on its return
    `ImageKind` frees a handed canvas `Show` didn't take. `Notice` is for
    callers with no document window; document windows use
    `DocumentEvents::notice`. `run_image_editor`:
    `RunImageEditor(application, files, folders, home, allocator, say)`,
    the run and Messages' lines; `main.cc` gives it the `sys/` parts and
    `MallocPixels`.
- **Entry points:** `main.cc`; tests use `core/*.h`, `png/editor_png.h`,
  the view headers and `run_image_editor.h`.

### Vendored libraries: `<P>`, `<Z>`, `vendor/libraries/`

- **Job:** R40, R41.
- **Interface:** `vendor/libraries/org.libpng/get.sh` and
  `vendor/libraries/net.zlib/get.sh`, pinned as Vendored releases; each
  bundle's `manifest.kdl` (`library visibility="private"` with R40's
  linkers) and `build.mk` (variables only: `ZLIB_LIB := libz.so.1`,
  `LIBPNG_LIB := libpng16.so.16`, sources, flags, licence files);
  `<P>/image-editor.dfa` (Approach).

### Bundle files and icons

- **Job:** R16's manifest, Edition layout's icons.
- **Interface:** `<IE>/manifest.kdl`; `<IE>/icons/image-editor.svg` and
  the eight `tool-<name>.svg`.

### Build: the Makefile

- **Job:** R43.
- **Interface:** `zlib` and `libpng` stamped target builds by own rules
  (Approach), libpng's on zlib's digest; `zlib-native` and
  `libpng-native` static builds for tests; `<DOC>`'s objects, built as
  `org.solibre.kdl`'s are and compiled into both apps; Image Editor
  linked to the toolkit and libpng; its icon rules; `EDITION_BUNDLES` and
  `STAGE_EDITION` for Edition layout; test kinds `image-editor-core`,
  `image-editor-png`, `image-editor-render`, `documents` and
  `toolkit-render`; `update-references` runs the new render kinds;
  `config/kind-map.txt`'s four rows, `internal/org.solibre.documents`
  among them.

### Smoke test: `scripts/smoke-desktop.sh`

- **Job:** R45, R49, Q4.
- **Interface:** Smoke test's rows after text-editor's, by the boxes
  files; references showing the dock retaken.

### Gates and tests

- **Job:** Testing, Boundary rules, R47, R48, Q1 to Q3, Q5, Q6.
- **Interface:** `scripts/check`: the new rules; `CXX_FOLDERS` gains
  `<IE>` and `<DOC>`, the C folders `<IE>`; `# No guide` for the manifest, SVG, PAM and `.dfa`
  files. `scripts/audit`: `fuzz_png.c` (Q2) and version 6 seeds; Mull
  subjects; `image-editor-speed` (Q3), a native program over `core/` and
  `canvas_view` on the toolkit's test platform.

## Boundary types

- **Wire to worker:** `set-slider` becomes `SliderProps` and
  `set-region`'s `track` a region's flag in `scene_tree`; core pointer
  events become `pointer` messages in `PointerDrag`, device pixels turned
  to whole units from the region's top left.
- **Worker to toolkit:** `pointer` becomes a `PointerEvent`, `slid` a
  `Slider`'s value, in `core/dispatch`; apps see no `protocol::` type.
- **Toolkit to Image Editor:** `Color` becomes the core's `Rgb` in
  `color_bar`; a `PointerEvent`'s units become a pointer pixel in
  `document_model` through `zoom`.
- **Canvas to screen:** a piece's `Rgba` become opaque `0x00RRGGBB` in
  `checker`, given to `Image::SetPixels` by `canvas_view`.
- **Files:** bytes become a `Canvas` in `image_codec` through the codec's
  rows; a `Canvas` becomes PNG bytes the same way, then `DocumentFiles`'
  chunks.

## Flows

- **Drawing** (R2, R3, R22 to R29, Q3): press on the canvas → worker
  `PointerDrag` → `pointer` (or kept, R3) → toolkit `OnPointer` →
  `document_model` → pointer pixel → `ImageDocument::Press`/`Motion` →
  `Drag` lays down into the canvas → rect → `canvas_view::Refresh`
  composites the touched pieces → `SetPixels` → one commit per turn. At the
  release, `Drag::End` → `UndoStep` → `UndoHistory::Push` → title.
- **Sliders** (R4, R5, R7, R8): press or key → worker sets the value,
  draws it next frame → `slid` (newest kept) → toolkit `Slider` →
  `OnChanged` → `document_model`'s size or the picker's channel.
- **Colors** (R10 to R15, R31, R32): well click → `ColorPicker::Of` shown and
  raised, the well active and ringed → a picker change → `PickerColor` →
  the active well's `SetColor` and `OnChanged` → `document_model`'s color.
  The eyedropper → `SetColor` without `OnChanged`, the picker following
  when that well is active.
- **Zoom** (R21): View item → `document_model` → `canvas_view::Show`
  resizes the box and pieces and recomposites → commit → the worker keeps
  the center (`keep-center`).
- **Open** (R37, R38): `DocumentState` `kRead` → `DocumentSession` →
  `DocumentKind::Read` → `DocumentFiles::Read` → `image_codec` → codec →
  `Opened`, `Unreadable` (Not PNG, Too large, Damaged) or `kNoMemory` →
  `ReadDone` → a document window or an alert.
- **Save, Save As…** (R22, R35, R36): pick → `DocumentSession` →
  `DocumentKind::EndDrag` (`ImageDocument::EndDrag`, its step pushed) →
  `SetEdited` → `DocumentState` → the Save window if untitled or Save As…
  → `kWrite` → `DocumentKind::Write` → `image_codec` encodes the canvas →
  `DocumentFiles::Save` → `Written` → `UndoHistory::MarkSaved` and the
  title.
- **Close** (R22, R35): Close Window, the close button or Super+W →
  `DocumentSession` → `EndDrag` on that window's document → `SetEdited` →
  `DocumentState::Close` → Save changes if edited, else
  `DocumentKind::Close`.
- **Quit** (R22, R35): `quit` → `DocumentSession` →
  `DocumentKind::Quitting` (Image Editor's closes the New Image window
  and the picker) → `EndDrag` on every document → `SetEdited` for each →
  `DocumentState::CanQuit` → Save changes for each edited one in turn, or
  the quit.
- **Undo** (R33, R34): Super+Z → `ImageDocument::Undo` → rect →
  `Refresh`.

## State and concurrency

- **Worker:** single-threaded; `SceneTrees` owns each slider's value and
  serial; `Interaction` the window's one `PointerDrag`; `AppOutbox` the
  kept `pointer`s and `slid`s.
- **Toolkit:** the thread of `Run` owns everything; `Application`'s
  `Impl` owns, through its `detail::` slot, the one `ColorPicker`, which
  holds the pointer to the active well, which the well clears when
  destroyed.
- **Image Editor:** single-threaded. `DocumentSession` owns the
  `DocumentState`, the documents' files and dialogs; each
  `document_model` its `ImageDocument` (canvas, undo, drag) and window
  settings; `canvas_view` only the pieces it sent.
  Reads, decodes, encodes and saves run on the loop's thread, while the
  worker goes on taking drags and sliders (R7).

## Errors

- **Worker:** a broken slider rule, a newer `seen`, or `min` not below
  `max` is a protocol error.
- **Toolkit:** `Error` values (R8, R9).
- **Image Editor core:** `NoMemory` from any allocation, changing nothing
  but what R33 says; the codec's status values.
- **Image Editor views:** codec statuses become `Unreadable` reasons or
  `ReadFailure::kNoMemory` in `image_codec`, then alerts through
  `DocumentSession`; a canvas New can't make is No memory for New, a
  drag's `NoMemory` No memory for drawing, and Clear Canvas's No memory
  for clearing, each through `Notice` or `notice`, keeping every document
  (R34, R50);
  `run_image_editor` prints Messages' lines.

## Dependencies

- **libpng 1.6.59** (`org.libpng`): PNG decoding and encoding, R36 to R38.
- **zlib 1.4** (`net.zlib`): libpng's deflate and inflate.
- Guides: the brief's. KDL, SVG, PAM and libpng's `.dfa` have none (Q6).

## Testing

- **Gate (native, sanitized, and again for coverage):**
  - `scene-rules`: the slider rules and limits.
  - `worker-core`: `slider_track`, `pointer_drag` (each R2 case, another
    button ignored), `interaction` (tracked regions, sliders' presses and
    keys, Shift and the wheel), `scroller` across and the corner,
    `window_scene`'s `keep-center`, `app_outbox` (the 1,024th and 1,025th
    motion, press and release never dropped, newest `slid`, a closed
    window's pointers dropped), each against a fake clock; `worker-render`:
    `slider`.
  - `toolkit-core`, `toolkit-api`: `PickerColor` (R14's acceptance),
    `Color`, `palette_layout`, `ColorPicker::Of` (one picker per
    `Application`), the widgets against a fake worker (R8 to
    R15, the active well destroyed, a 33rd slider); `toolkit-render`:
    `color widgets` and `colors window`.
  - `documents`, `text-editor-core`, `text-editor-render`: the moved
    tests, unchanged in what they check; `documents` also checks, over a
    fake `DocumentKind`, that `EndDrag` and `SetEdited` come before Save,
    Save As…, Close and a quit reach `DocumentState`, that an `EndDrag`
    notice shows before the command goes on, that the start and
    `reopen` add an untitled document without calling `New`, that a
    `Notice` keeps every document, that the kind never calls back into
    the session during a command, and that every alert carries the app's
    title.
  - `image-editor-core`: `raster` (R24 to R29's acceptance and coverage
    bounds), `flood_fill`, `drag` (a stroke crossing itself, a shape's
    restore, the smallest rectangle, no step for no change, `End` short
    of memory for its step taken back with the history kept),
    `image_document` (`ClearCanvas` short of memory changing nothing),
    `undo_history` (both limits, Edited after a dropped saved step, a step
    that can't be held), `checker`, `zoom`, `new_size`, each failing
    allocation.
  - `image-editor-png`: the codec on PNG files of every color type and
    bit depth, interlaced, with `tRNS`, truncated, oversized, a bad
    critical CRC, and failing allocations; save then open gives the same
    pixels and only `IHDR`, `IDAT` and `IEND`.
  - `image-editor-render`: the Reference cases and the run's lines, over
    fakes of the file system, with Close, Save and a quit during a drag
    whose stroke is the only change (R22).
  - bats: `edition_image.bats` (R43's entries, `image-editor` `NEEDED`
    only libc, libc++, the toolkit and `libpng16.so.16`; libpng only
    `libz.so.1` and libc), `make_noop_build.bats`, `component_rebuilds.bats`.
- **Audit:** the harnesses (Q2), Mull and gcovr (Q1), `image-editor-speed`
  (Q3), the smoke test (Q4), `scan-dev-image` (R41).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Documents |
| R2 | Schemas, Scene worker core (`pointer_drag`, `interaction`), Toolkit |
| R3 | Scene worker core (`app_outbox`), Scene rules |
| R4 | Schemas, Scene worker core (`slider_track`, `interaction`, `frame`, `app_outbox`), Scene rules |
| R5 | Schemas, Scene worker core (`scene_tree`) |
| R6 | Scene worker core (`scroller`, `layout`, `interaction`, `scene_draw`) |
| R7 | Scene worker core |
| R8 | Toolkit, Scene rules |
| R9 | Toolkit (`color.h`) |
| R10 | Toolkit (`ColorWell`, `ColorPicker`) |
| R11 | Toolkit (`Palette`, `palette_layout`) |
| R12 | Toolkit (`ColorPicker`) |
| R13 | Toolkit (`ColorPicker`, `color_model`) |
| R14 | Toolkit (`color_model`) |
| R15 | Toolkit (`ColorPicker`, `ColorWell`) |
| R16 | Image Editor views, Bundle files and icons, Build, Boundary rules |
| R17 | Image Editor views (`image_main`, `new_image_window`), Image Editor core (`canvas`), Document handling (`document_session`) |
| R18 | Image Editor views (`document_window`, `document_model`), Document handling (`titles`) |
| R19 | Image Editor views (`image_menu`, `document_model`), Document handling (`file_menu`) |
| R20 | Image Editor views (`canvas_view`), Image Editor core (`checker`), Scene worker core (`layout`) |
| R21 | Image Editor views (`canvas_view`), Toolkit (`ScrollView`), Scene worker core (`window_scene`), Schemas |
| R22 | Image Editor views (`document_model`, `image_main`), Image Editor core (`image_document`, `zoom`), Document handling (`document_session`) |
| R23 | Image Editor views (`tool_strip`, `document_model`) |
| R50 | Image Editor core (`drag`, `image_document`), Image Editor views (`document_model`, `document_window`, `image_main`), Document handling (`document_session`, `document_state`, `alert_texts`) |
| R24 to R29 | Image Editor core (`raster`, `drag`) |
| R30 | Image Editor core (`flood_fill`, `drag`) |
| R31 | Image Editor core (`drag`), Image Editor views (`color_bar`) |
| R32 | Image Editor views (`color_bar`, `document_model`), Image Editor core (`drag`) |
| R33 | Image Editor core (`undo_history`, `image_document`) |
| R34 | Image Editor core (`image_document`), Image Editor views (`document_model`, `document_window`), Document handling (`document_session`, `alert_texts`) |
| R35 | Document handling (`document_session`, `alert_texts`), Image Editor views (`image_main`, `image_codec`) |
| R36 | PNG codec, Image Editor views (`image_codec`), Document handling (`sys/`) |
| R37 | PNG codec, Image Editor views (`image_codec`, `image_main`) |
| R38 | PNG codec, Vendored libraries (`image-editor.dfa`) |
| R39 | Image Editor views (`run_image_editor`) |
| R40 | Vendored libraries, Build |
| R41 | Vendored libraries, Gates and tests |
| R42 | Drawing and theme |
| R43 | Build, Gates and tests |
| R44 | Documents, Boundary rules, Build (`kind-map.txt`) |
| R45 | Smoke test, every component |
| R46 | Documents |
| R47 | Gates and tests |
| R48 | Gates and tests, Build |
| R49 | Smoke test |
| Q1 | Gates and tests |
| Q2 | Gates and tests, PNG codec |
| Q3 | Gates and tests (`image-editor-speed`), Image Editor core, Image Editor views (`canvas_view`) |
| Q4 | Smoke test |
| Q5 | Boundary rules |
| Q6 | Gates and tests |

## Boundary rules

Each is a `check-lines.sh` rule run by `scripts/check` unless it says
otherwise; the earlier rules stand. Each new or widened rule is written,
and seen to fail on a planted breach, before the code it covers.

- **Scene rules are pure** (`scene-include`): unchanged.
- **The toolkit's layers** (`toolkit-escape`) and **public headers are
  self-contained** (`toolkit-public-include`): over the new headers.
- **Image Editor's core is pure** (`image-editor-core-include`, new): `<IE>/core/`
  names standard headers and its own `core/` only.
- **Only the codec names libpng** (`png-include`, new): `png.h`,
  `pngconf.h` and `pnglibconf.h` only in `<IE>/png/`, which names nothing
  else of ours; nothing names `zlib.h` or `zconf.h` but libpng's build.
- **Apps use only the toolkit's public API** (`app-include`): over `<IE>`
  as over Text Editor; both apps' views, `main.cc` and tests may also name
  `documents/document_session.h`, `documents/core/document_ports.h` and
  `browse/` entry headers, Image Editor's also `png/editor_png.h`, and
  `documents/sys/document_files.h` and `browse/sys/folders.h` only from
  `main.cc` and tests.
- **Document handling's layers** (`documents-include`, new, over
  `<DOC>`): `documents/core/` names standard headers and its own
  `core/`; `documents/sys/` also system headers and `<solibre/paths.h>`;
  the views and `document_session` also the toolkit's public headers and
  `browse/` entry headers; `<DOC>`'s tests also `documents/core/*.h` and
  the view headers. `cxx-system-include` allows system headers in
  `<DOC>/documents/sys/`.
- **Each program speaks only its interfaces** (`program-protocol`): Image
  Editor and `<DOC>` name no `protocol/` header.
- **No Wayland or X11** (`no-foreign-display`), **no path literal**
  (opengrep): over `<IE>`.
- **Vendor sources stay pristine:** the build reads `vendor/` and writes
  only its work folder (as now).
- **The worker opens no path:** its allow-list is unchanged.
- **Links** (audit, `edition_image.bats`): as Testing's bats line; the
  display core and both helpers gain none, and stay within Q5's 2,000
  lines (`helper sizes`, unchanged).
- **Private libraries** (`check-bundles.sh`): `org.libpng` linked by Image
  Editor alone, `net.zlib` by libpng alone.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-14 | Document handling, Text Editor | `DocumentSession` takes `icons`; `Start(opening)` builds the File menu; `AddOpened` dropped (`Show` through the kind, `DocumentEvents` for what a window tells); `EndDrag` gives `optional<bool>`; `New` gives `bool`; `Write` pairs with `Saved`; `Settled` added; `core/` may name Files' browse core headers | The refactor found the Save and Open windows need Files' icons folder, a kind holding a session pointer would be circular, a no-op `EndDrag` has no Edited to give, and titles use Files' `Printable` |
| 2026-12-14 | Document handling, Image Editor views | The start and `reopen` add the untitled document without asking the kind; `New` only for File ▸ New | spike-1 spec-reviewer 1, bug-reviewer 1: `New` at the start showed the New Image window, against R17 |
| 2026-12-14 | Document handling, Image Editor views, Image Editor core, Errors | `DocumentSession::Notice` and `DocumentEvents::notice` (`AlertKind::kNotice`) show No memory for New and No memory for drawing, keeping every document; a drag's `NoMemory` never goes to `refused` | spike-1 spec-reviewer 2 and 3, bug-reviewer 3 and 4: R50; `refused` closed an edited document, and `Shown::kNoMemory` lost New's size |
| 2026-12-14 | Document handling | `FocusedDocument()`, the one record of focus | spike-1 architecture-reviewer 6: the kind kept a second copy |
| 2026-12-14 | Document handling | `document_session.h` names no private header: a pimpl | spike-1 architecture-reviewer 7: the entry header pulled in the state and views |
| 2026-12-14 | Schemas, Toolkit | `pointer`'s ±1,048,576 bound; `Slider::Make` | spike-1 spec-reviewer 4 and 10: spec's App interface and Toolkit API now say so |
| 2026-12-14 | Approach (libpng, zlib) | GNU ld, not lld: no `--undefined-version`; `pnglibconf.mak` needs zlib's `CPPFLAGS`; the `.dfa` leaves `READ_INTERLACING` unset; `png_get_IHDR` | spike report: the design's points to confirm |
| 2026-12-14 | Image Editor core | `Drag::End`'s `NoMemory` covers its step's pixels (R50); `UndoHistory::Clear` only when `Push` can't keep a made step (R33) | spec-5 spec-reviewer 1: R50 and R33's boundary |
| 2026-12-14 | Image Editor views | `ImageMain` owns `ImageKind` and the session as separate members and reaches the session itself; Create hands its canvas to `ImageKind`, `AddUntitled` runs `Show` before returning, an untaken canvas freed; `Notice` for callers with no document window | design-3 architecture-reviewer 1 and 2: the owner was unnamed, risking the cycle back, and the canvas hand-off's timing was unsaid |
| 2026-12-14 | Document handling, Approach, Testing | `EndDrag` gives `DragEnded` with the notice's text, which the session shows before the command goes on; a drag's `NoMemory` at `End` restores the press's pixels and keeps the history | spike-2 spec-reviewer 1, bug-reviewer 1: the early end's alert had no way to the session, and the spike dropped the history |
| 2026-12-14 | Image Editor core, Image Editor views, Errors, Testing | `ClearCanvas` gives `NoMemory`, nothing changed, shown as No memory for clearing | spike-2 spec-reviewer 2: spec R34's new clause |
| 2026-12-14 | Document handling | `DocumentEvents::notice` takes the message; `kNotice` carries it in the effect's own `message`, not `name` | spike-2 architecture-reviewer 1 and the spike's `notice` signature |
| 2026-12-14 | Image Editor views | `ImageMain` gives `ImageKind` a close-New-Image function beside the open one, its only ways out; `Quitting` uses it | design-4 architecture-reviewer 1: `Quitting` closed a window the kind couldn't reach |
| 2026-12-14 | Traceability | R34's row gains Document handling (`document_session`, `alert_texts`) | design-4 architecture-reviewer 2: No memory for clearing reaches the screen through them, as R50's does |
| 2026-12-14 | Document handling | `AlertTextOf` takes the `ShowAlert` effect, each kind reading its own fields | design-4 architecture-reviewer 3: positional fields let `message` pass in `name`'s place |
