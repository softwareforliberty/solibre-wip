# Design: toolkit-demo

## Kind of software

Kinds and conventions as in `docs/specs/display-core/design.md`,
`docs/specs/scene-workers/design.md` and
`docs/specs/seat-helper-split/design.md` (stamps, digests, flags files,
`<bundle>-<layer>` test kinds, `check-lines.sh` rules, Mull, fuzz, the edge
lint), which this design extends:

- **OS components** (the OS components guide): the scene worker and the
  display core stay pure cores with thin edges and one single-threaded
  event loop each; the worker stays the sandboxed half. The process helper
  changes by one request field.
- **A system library** (the Libraries guide, with the OS components
  guide's System libraries rules): the toolkit, a public interface over a
  pure core, ports and adapters, with hidden symbols and an export list.
- **A small desktop application** (the Desktop applications guide, scaled
  to a small utility): the demo, a pure state module and a view that wires
  widgets to it.
- **A code generator** (`tools/protogen/`) and a test tool
  (`tools/imagecmp/`), scaled to small tools.
- **Build tooling, vendored libraries, test tooling and gates.**

`<D>` is `src/org.solibre.display`; `<W>`, `<C>`, `<PH>` and `<T>` are its
`display-worker/`, `display-core/`, `process-helper/` and `test-client/`;
`<K>` is `src/org.solibre.toolkit`; `<A>` is `src/org.solibre.demo`.

## Approach

Each `set-` message carries a node's whole state; the worker keeps it in
`SceneTrees` as now. On each commit or resize, the worker's per-window
`WindowScene` lays the tree out (flexbox, `layout`), lays its text out
(`text_layout`, over HarfBuzz through `TextShaper` and over libunibreak and
SheenBidi through a new `UnicodeText` port), and then, at each frame,
**resolves** the tree into a `ResolvedFrame`: every node's final device
box, clip, colours (state roles and running animations applied), opacity,
text lines, caret, selection, ring, indicator and bar. Damage is the
difference between the new resolved frame and the last one drawn, so
every source of change (commit, state, animation, scroll, caret, resize,
variant) damages exactly the nodes it changed (R11). `scene_draw` turns a
resolved frame into a `DrawList`, clipped to that damage, as now.

Input reaches `WindowScene` as now (pointer, key, focus) plus `scroll` and
`resize`. Its `Interaction` hit-tests against the last resolved frame
(what the user sees), keeps the states, focus and grabs, and gives
`Effects`: edits for the `FieldEditor`s, calls for the `Scroller`s and app
messages, which `WindowScene`, their owner, applies. What the app must hear
goes through an `AppOutbox`, which coalesces `edited`, `rows-wanted` and
`resized` while the app connection is full; `Worker` asks `PingWatch` for
each due ping and hands it to `AppOutbox` (R48). The worker
gains a clock and a deadline: its loop waits with `epoll`'s timeout until
`Worker::NextDeadline()`.

The core gains resizing (a resize grab in the router, clamped by
`WindowStack`, one outstanding `resize` per window, one the connection
couldn't take sent again), scroll routing, key
repeat, cursor shapes and the not-responding mark. The process helper's
`start-app` gains `program`.

The toolkit keeps, for each window, a model of every node's properties
(`core/`), validates each setter with the same rule module the worker uses
(`<D>/scene/`, R56), and runs its loop as a pure driver, `ToolkitCore`,
whose every turn ends by flushing the dirty nodes as one transaction (R52).
The public classes (`api/`) are retained widget objects over that model,
reached from `core/` only through the event interfaces `core/` declares;
`sys/` implements `core/`'s ports: the socket, the clock, the `eventfd`
wake, sealed pixels and the `poll` wait. The demo is a view over a pure
`DemoState`.

Decisions, each with what wasn't chosen:

- **Damage by diffing resolved frames.** Not chosen: marking damage at each
  source of change, which spreads one rule over commit, state, animation,
  scroll and caret code.
- **One rule module for the worker and the toolkit,** `<D>/scene/`: the
  kinds' child rules, the limits, the roles and the parsers of property
  values. Every rule is one predicate there; the worker rejects with it and
  the toolkit refuses with it, and neither tests a rule another way, so
  the two can't drift (R56). Not chosen: copies in each; the toolkit
  checking nothing and the worker ending it, which breaks R56. It is not in
  `<D>/shared/`, which both helpers' line budgets count.
- **Unattended decision:** the item and container properties are inline
  **struct fields**, a new protogen field kind (a struct's fields encoded
  in place, with no count), so the eight `set-` messages share one
  definition. Not chosen: the about 20 fields written out in each message,
  which would drift; a `list` of exactly one, which every caller unwraps.
- **Unattended decision:** on the wire, a length that takes `auto` or
  `none` is an `i32` from −1, −1 meaning it; spacings, durations, colours,
  offsets and `from` and `to` are strings that `scene/values` parses. Not
  chosen: every property a string, which moves range checks out of the
  generated decoder.
- **Unattended decision:** the worker tracks Shift and Control itself from
  the `key` events it is sent (`Shift_L`/`_R`, `Control_L`/`_R` press and
  release; cleared on `focus` false); Shift+Tab is `ISO_Left_Tab`. The
  spec's `key` and `pointer` carry no modifiers, so this keeps to them. Not
  chosen: a `modifiers` field on `key` and `pointer`, which is sturdier (a
  modifier held while another window had focus is missed) but changes the
  spec's interface; worth a later revision.
- **Unattended decision:** `opacity` multiplies the alpha of every command a
  node and its children draw; `DrawImage` gains an alpha. Not chosen:
  off-screen group layers, which cost a renderer feature and a buffer per
  layer for a difference only overlapping children show.
- **Unattended decision:** the worker's time comes through its port
  (`WorkerOutput::Now()`, `steady_clock`), and its loop sleeps with
  `epoll_pwait`'s timeout, so the allow-list gains no call. Not chosen: a
  `timerfd`, one more descriptor and two more calls for the same wait.
- **Unattended decision:** libunibreak and SheenBidi sit behind
  `<W>/core/unicode.h`, implemented in `<W>/sys/unicode.cc`, built into the
  worker alone (R7). Not chosen: `<D>/text/`, which is in the graphics
  archive the core links.
- **Unattended decision:** a face whose font has colour glyph tables
  (`FT_HAS_COLOR`) gives HarfBuzz's advances and no masks, which is R19's
  rule for Noto Color Emoji without naming a file. Not chosen: matching the
  emoji bundle by name.
- **Unattended decision:** the process helper opens the demo's program at
  its start, as it opens the other two, but a demo that can't be opened
  leaves an empty descriptor, and `start-app` with `demo` then gives
  `ENOENT`, which the core prints as `cannot start the demo` (Messages). Not
  chosen: a missing demo ending the helper, which takes the whole display
  down for one app.
- **Unattended decision:** `Application` owns its windows:
  `CreateWindow` gives a reference, and a window closed by `Close` or its
  close button is destroyed at the end of that turn, after its transaction.
  Not chosen: windows owned by the app's code, which a close button would
  destroy under it.
- **Unattended decision:** the toolkit's loop is `core/`'s `ToolkitCore`
  over ports, and `api/` reaches `sys/` through one factory, `core/`'s
  `ConnectPlatform`, which `sys/` defines. Not chosen: the loop in `sys/`,
  which puts R52 to R57 in an edge; a `toolkit-escape` exception letting
  `api/application.cc` name `sys/`, a second path past the layers.
- **Unattended decision:** the toolkit's sends wait (`poll` for writable)
  when the socket is full; the app thread is the one that waits, and the
  worker never waits on its app, so nothing deadlocks. Not chosen: an
  unbounded send queue in the app.
- **Unattended decision:** the demo's buttons row gives its children
  `shrink` 0. At 560 units its about 470 units fit; at the minimum width,
  312 units inside the padding, they don't, and the row runs past the
  card's padding, cut by the window (R15), rather than shrinking each
  button below its text. Not chosen: the default `shrink` 1, which draws
  each button's text over its neighbours. Flagged: the spec's row can't fit
  the minimum width either way.
- **The docs step needs no change.** In a Bash `case` pattern `*` matches
  `/`, so `scripts/check`'s `src/*/*.h` already matches
  `src/org.solibre.toolkit/include/solibre/toolkit/widget.h`, and
  `scripts/docs.sh` already finds `src/*/docs/Doxyfile`. A `check_docs.bats`
  case pins it. Not chosen: widening the pattern.
- **The list's height is checked, not forced.** At 560 × 640 the parts above
  the list take about 308 units, leaving it about 284 (568 pixels at scale
  2), above the smoke rows' 150 units (300 pixels). The `demo scale 2` case
  fails when the list's box is under 150 units, so a change that squeezes it
  fails the gate rather than the smoke test. Not chosen: a `min-height`,
  which would push the list out of the 480-unit minimum window.

## Components

### Schemas and generator: `<D>/protocol/`, `tools/protogen/`

- **Job:** R8, R10's wire side, Q2's decoders.
- **Interface:**
  - `app.kdl`, `worker.kdl` and `processes.kdl` at version 2, with the
    spec's tables written out as `message` nodes and the lengths as
    [Approach](#approach) says: structs `item` (the common and item
    properties) and `container` (fill, border, border width, radius, clip,
    the four paddings), used inline by the `set-` messages (`set-field`'s
    `clip` is not sent); enums for `direction`, `justify`, `align`,
    `align-self`, `wrap`, `overflow`, `property`, `easing`, `scroll-source`,
    `cursor-shape` and `app-program`. Every box's `direction` starts at
    `none`, so version 1's trees lay out as they did.
  - `model.py` gains `StructType`; `schema.py` checks a struct field names a
    declared struct and that no struct holds itself; `layout.py` counts its
    fields in place; `render.py` encodes and decodes it in place.

### Scene rules: `<D>/scene/` (new, pure)

- **Job:** R10's rules and limits, R27's roles, the value syntax of
  [Scene nodes](spec.md#scene-nodes), [Tokens](spec.md#tokens) and
  `animate`; Q2's second harness.
- **Depends on:** the standard library and `protocol/app.h`.
- **Interface:**
  - `limits.h`: every limit of scene-workers' and this spec's
    [Limits](spec.md#limits), as constants (moved from `scene_tree.cc`).
  - `rules.h`: one pure predicate per row of scene-workers' and this
    spec's [Tree rules](spec.md#tree-rules) and [Limits](spec.md#limits)
    (the version 1 rows moved from `scene_tree.cc`), over the generated
    `item` and `container` structs, a kind's fields and the facts the
    caller supplies, each `std::expected<void, Rule>`: among them
    `CheckChild(parent kind, child kind, parent's child count)` (the
    Children column of [Scene nodes](spec.md#scene-nodes): "a control under
    a `button`" is a control as its child, as that column and the spec's
    other "under"s say), `CheckRow(row, rows, held)`,
    `CheckRowsAgainst(rows, highest held row)`, `CheckItem(item)` (each
    `max-` against its `min-`) and `CheckFieldText(text, max_length)`.
    `WindowCounts` (nodes, text bytes, transitions and running animations)
    checks each change against `limits.h`. `Rule` has one value per rule,
    and `Describe(Rule)` gives the worker's problem text.
    `IsAccessibilityRole(name)` is R27's check.
  - `values.h`: `ParseOffset`, `ParseSpacing`, `ParseDuration`,
    `ParseColourValue` and `ParseAnimated(property, text)`, each
    `std::expected<Value, std::string>`; a token or role name is kept as a
    name for the worker to resolve.

### Drawing, text and render: `<D>/drawing/`, `<D>/text/`, `<D>/render/`

- **Job:** R19's shaping and fallback, R24's ring and R72's rounded thumb
  (existing rounded commands), opacity, the new theme rules (R60).
- **Interface:**
  - `glyphs.h`: `TextShaper` gains `ShapeRun(FaceRef, text, Direction,
    Script) -> ShapedRun` (glyphs with their cluster byte offsets and
    advances), `Covers(FaceRef, char32_t) -> bool` and `Metrics(FontId)`.
    `Script` is an ISO 15924 tag, which `Fonts` maps to HarfBuzz's. `FaceRef {FontId token; std::optional<std::size_t>
    fallback;}`: a fallback is sized and weighted as the token. `Shape`
    stays for the core.
  - `theme`: `LoadTheme` reads `fallback` nodes and the duration and
    spacing role rules (R60); `FontFiles` lists the fallbacks' files after
    the tokens'; `roles` gains the new required roles in the table's order.
  - `draw_list`: `DrawImage` gains `alpha`.
  - `text/fonts`: `Fonts` implements the new calls over FreeType and
    HarfBuzz, sizing each `(file, size, weight)` face lazily, with no
    masks for a colour face (Approach).

### Scene worker core: `<W>/core/`

- **Job:** R10 to R46 and R47 to R49's worker side, R72 to R75.
- **Depends on:** as now, plus `scene/`.
- **Interface:**
  - `scene_tree`: `Node` is the common `Item` and a `std::variant` of each
    kind's properties. `Apply` takes version 2's messages and the new
    [Tree rules](spec.md#tree-rules) and Limits rows through `scene/`.
    Transitions and animations are kept per node as their specs;
    `EndAnimation(window, node, property)` drops one, so the tree's count is
    the running count (Limits). `ApplyEdit(window, node, text) -> serial`
    writes a worker edit into the pending and committed copies, so a commit
    never loses it, and `set-field`'s `seen` is checked against that serial
    (R35). `Apply` tests every rule and limit through `scene/rules.h`
    alone, its counts kept in each window's `WindowCounts`. `CommitResult` gives, per changed node, what changed (structure,
    layout, paint, text) and the old value of each transitioned property.
  - `unicode.h`: the `UnicodeText` port: `LineBreaks(text)` (mandatory,
    allowed or none at each byte), `Graphemes(text)`, `Words(text)` (segments,
    each a word or not), `Bidi(paragraph) -> BidiParagraph` (base level, a
    level per byte), `Reorder(paragraph, line) -> visual runs` and
    `Scripts(text)` (a `Script` per byte, common and inherited characters
    resolved as SheenBidi's script locator resolves them), the inputs of
    run itemisation.
  - `text_layout`: `TextLayouter(TextShaper &, UnicodeText &)`, which
    `Worker` builds after each successful `UseTheme`, over that theme's
    shaper, and shares between its windows; until the first theme there is
    none, and no window is laid out. `Lay(const TextSpec &, width) ->
    std::shared_ptr<const TextLayout>` applies R16 to R19 and caches by spec
    and width; `MaxContent(spec)` serves R13. A `TextLayout` holds its lines
    (visual runs of `GlyphRun`s, baselines, widths) and, for a field, each
    grapheme boundary's caret x, `HitTest(x)` and the word segments.
  - `layout`: `LayOut(const Tree &, SizeD, TextLayouter &) -> Layout`: R12's
    flexbox for `row` and `column`, R12's placement for `none`, R13's
    content sizes, scroll content and list rows. `Layout::Box(node)` is in
    logical units before offsets; `ResolveOffset(offset, node)` turns a
    percentage into units against the parent's box less padding, at each
    layout. Lengths are `double`; content heights of lists use 64 bits.
  - `tokens`: `ResolveColour(role, ControlStates, theme, variant)` applies
    R20's state order before scene-workers' Tokens steps;
    `ResolveSpacing` and `ResolveDuration` ([Tokens](spec.md#tokens)).
  - `motion`: `CubicBezier` for R45's easings, colour and number
    interpolation, and `Animator`: transitions and animations per
    `(node, property)` (R43, R44) and state colour tracks per
    `(node, colour slot)` over `motion.state` (R43, R72). `OnCommit(result,
    now)`, `Shown(node, property, committed value, now)`,
    `ShownColour(node, slot, target, now)`, `Ended(now)`, `Running(now)`,
    `Snap()` (a variant change moves nothing).
  - `scroller`: `Scroller`, one per scroll or list node: the offset, the
    wheel's eased target (R38), the glide (R39), the indicator's and bar's
    show and fade times (R40, R72), the thumb's drag (R74) and the track's
    page repeat (R75), with `NextDeadline()` and `Animating(now)`.
    `Thumb(node height, content height, offset)` is the spec's Thumb, used
    by both the indicator and the bar.
  - `rows`: `WantedRows(list, offset, height)` and `RowsTracker`, which
    gives a `rows-wanted` range only when it holds a row not held and
    differs from the last sent (R42).
  - `field_editor`: `FieldEditor`, one per field: caret, anchor, sideways
    scroll and the last press for R32's double press. `Key(FieldKey,
    shift)`, `Insert(text, max_length)`, `PressAt(x, shift, now)`,
    `DragTo(x)` each give the new text, if any, and the new caret, over the
    field's `TextLayout` (R29 to R33). `CaretShown(now, focused)` and
    `NextBlink(now)` are R28's timing.
  - `focus`: `NextFocusable`, `PreviousFocusable`, `FirstField` and
    `StillFocusable` over the tree (R23).
  - `interaction`: `Interaction`, one per window: hover, press and its grab,
    the bar band's precedence (R73), modifiers, focus. `OnPointer`, `OnKey`
    and `OnScroll` take the event and the last `ResolvedFrame` and give
    `Effects`: app messages (`region`, `key`, `submitted`), edits, scroller
    calls, focus moves (with R41's scroll into view), the cursor shape
    (R50) and whether to redraw. It calls no `FieldEditor` or `Scroller`;
    `WindowScene` applies the edits and scroller calls. `States(node)` gives
    a control's states (R20, R21, R25, R26). It replaces `RegionTracker`,
    giving `region` nodes' events too (scene-workers R29), so
    `core/regions.{h,cc}` and `test_regions.cc` go.
  - `frame`: `Resolve(const FrameInputs &) -> ResolvedFrame` (R14's
    rounding, R15's clips, R20, R24, R28, R29, R40, R42's placeholders,
    R72, opacity, offsets) and `Diff(previous, next) -> Region`. A
    `ResolvedNode` keeps its box in units and in device pixels, so
    `Interaction` hit-tests what is shown.
  - `scene_draw`: `DrawFrame(DrawList &, const ResolvedFrame &)`, replacing
    `DrawWindow`; `BufferSize` and `DeviceBounds` stay.
  - `window_scene`: `WindowScene`, one window's live model, owning its
    `Layout`, `Animator`, `Interaction`, `FieldEditor`s, `Scroller`s,
    `RowsTracker`s and last `ResolvedFrame`. `OnCommit`, `OnPointer`,
    `OnKey`, `OnScroll`, `OnFocus`, `Resize(size)`, `SetVariant`,
    `OnTime(now)`, `NextDeadline()`, `WantsFrame(now)`, `Frame(now) ->
    {DrawList, Region}` and `TakeEvents()` (app messages, edits, cursor
    changes).
  - `app_outbox`: `AppOutbox`: messages to the app in order; while the
    connection is full it keeps only the newest `edited` per field,
    `rows-wanted` per list and `resized` per window, and one due `ping`,
    which it sends first at `OnAppWritable`; it drops others as
    scene-workers R6 does (R34, R42, R47, R48). It reports the serial of
    each ping the connection took, at once or at `OnAppWritable`, and
    never names `PingWatch`.
  - `ping`: `PingWatch`: `AfterSend(now) -> std::optional<serial>` (R48's
    rule: a ping is due, and outstanding from then, its 5 seconds counted
    from then, whether the connection takes it at once or `AppOutbox` keeps
    it), `Taken(serial)`, `Pong(serial) -> std::expected<bool, std::string>`
    (true when it ends not responding; a pong of no taken outstanding ping
    is a protocol error), `OnTime(now) -> bool` (became not responding) and
    `Deadline()`. A kept ping is never dropped, so an app that reads again
    always gets it and can end its mark.
  - `window_buffers`: after `resized`, the old-size buffers are retiring:
    one released is dropped at once, one held when the core releases it
    (Limits). `ReadyAt(now)` holds frames 16 ms apart (R46).
  - `worker_output`: gains `Now()`, `ToApp` reporting whether the
    connection took the message, and the new `ToCoreMessage`s.
  - `worker`: `Worker(WorkerOutput &, UnicodeText &)` gains `OnTime()`,
    `NextDeadline()`, `WantsAppWritable()` and `OnAppWritable()`. It alone
    sequences the ping: after each app message `AppOutbox` accepts, it
    calls `PingWatch::AfterSend` and passes any ping to `AppOutbox`, and it
    calls `Taken` with each serial `AppOutbox` reports. After each
    successful `UseTheme` it builds a new `TextLayouter` and marks every
    window's layout and text stale; it routes
    `scroll`, `resize` and `key`'s `repeat` to the window's scene, sends
    `resized`, `cursor`, `not-responding` and `responding`, and stamps each
    `frame`'s `draw-time` from `Now()` at the start of its layout.

### Scene worker edges: `<W>/sys/`, `main.cc`

- **Job:** R7's linking, R46's waits, R34's writable wait; the sandbox
  constraint.
- **Interface:**
  - `sys/unicode`: `Unicode`, the `UnicodeText` over libunibreak and
    SheenBidi. libunibreak's `init_linebreak` and its kin run in its
    constructor, before the sandbox.
  - `sys/loop`: waits with the timeout to the handler's `NextDeadline()`,
    calls `OnTime()` when it passes, and watches the app connection for
    writing while `WantsAppWritable()`. `LoopHandler` gains those calls.
  - `sys/output`: `Now()` and `ToApp`'s `EAGAIN` as "not taken".
  - `main.cc`: builds `Unicode` before the sandbox. The allow-list gains
    only what the spike sees the worker call, none of R21's classes.

### Display core: `<C>/core/`

- **Job:** R36, R37, R47 to R50 and the core's rows of R5, R46, Frame times,
  Window record, Decorations, Cursors and Messages.
- **Interface:**
  - `input_events`: `Scroll {source, dx, dy, stop}`; `KeyPress` gains
    `keycode` and `repeats`, `KeyRelease` `keycode`.
  - `key_repeat` (new): `KeyRepeat`: `Press(keycode, repeats, press, now)`,
    `Release(keycode)`, `FocusLost()`, `OnTime(now) ->
    std::optional<KeyPress>` and `Deadline()`, by R36's times.
  - `windows`: `Window` gains its minimum, `resizable`, `not_responding` and
    the size of the buffer it shows. `At` gives `Part::kResize` with a
    `ResizeEdge`, by [Decorations](spec.md#decorations)' precedence.
    `Resize(key, edge, start box, dx, dy) -> PixelRect` applies R47's
    bounds.
  - `decorations`: the resize bands; the mark (fill and title text); the
    content box filled with `window.background` under a frame smaller than
    it.
  - `cursors` (new): `CursorShape` (arrow, I-beam, four two-headed arrows),
    each shape's outline and `CursorBounds` ([Cursors](spec.md#cursors)).
  - `session`: `SetCursorShape`, damaging the old and new bounds.
  - `router`: a press on a resize part starts a resize grab, whose motion
    gives `Resize` events and keeps its shape; `Scroll` goes `ToWorker` to
    the window under the pointer (R37); `CursorFor(hit, worker shape)`
    chooses R50's shape.
  - `workers`: `WorkerState::Check` gains Limits' rows (one outstanding
    `resize`; `resized` only answering one; buffers and frames of the new
    size after it); `ResizeState` per window keeps only whether a `resize`
    is outstanding and the size last sent, the wanted size being
    `WindowStack`'s. A `resize` is outstanding only once the worker's
    connection took it; one it couldn't take (scene-workers R6) leaves the
    window's resize due, sent at the core's next turn with `WindowStack`'s
    size then, and a due resize keeps the core's `NextDeadline` at most
    16 ms away. Old-size buffers are released once a new-size frame is
    shown. `not_responding` is per worker.
  - `frame_stats`: `worker-partial` and `worker-full` from each `frame`'s
    `draw-time`, full when its damage covers more than half its window.
  - `window_record`: `not-responding`, below `unresponsive`.
  - `startup`: `ReadStartupFile` gives `StartupEntry {AppProgram program;
    std::string title;}`, R5's `app` node included; `StartupQueue` holds
    entries.
  - `process_queue`: `StartsTestClient` becomes `StartsApp` (an entry's
    index).
  - `display_model`: handles the new worker messages and `Scroll`, runs
    `KeyRepeat` from `OnInput` and `OnTime` (its deadline joins
    `NextDeadline`), sends `resize` per `ResizeState`, and prints the
    not-responding lines. `CoreOutput::StartTestClient` becomes
    `StartApp(StartupEntry)`, and `CoreOutput::Send` reports whether the
    worker's connection took the message.
  - `messages`: the three lines of [Messages](spec.md#messages).

### Display core edges: `<C>/devices/`, `<C>/sys/`

- **Job:** R36's and R37's input, R6's request.
- **Interface:** `devices/input` turns libinput's
  `POINTER_SCROLL_WHEEL` (its v120 values), `_FINGER` (a stop when both
  axes read 0) and `_CONTINUOUS` into `Scroll`, in points. `devices/keymap`
  gives `repeats` from `xkb_keymap_key_repeats`. `sys/process_client` sends
  `start-app` with `program`. `sys/`'s `CoreOutput::Send` reports a worker
  send that met `EAGAIN` as not taken.

### Process helper: `<PH>/`

- **Job:** R6; Q6.
- **Interface:** `Program` gains `kDemo`. `Processes::Handle(StartApp)`
  maps `program`, and gives `EINVAL` for an empty title with `test-client`
  or a non-empty one with `demo`. `ProcessTable` takes the demo's
  descriptor, which may be empty (Approach), and picks each program's
  image, name and argument from one table. `main.cc` opens the three
  programs through one loop over `{name, path, required}`.

### Test client: `<T>/`

- **Job:** R9.
- **Interface:** `Client` speaks version 2: `create-window` with
  `resizable` false and its size as the minimum, every node at its version
  1 place under a root of `direction` `none`, and `Handle(ping)` gives its
  `pong`.

### Toolkit: `<K>/`

- **Job:** R3, R51 to R57, R27's roles and labels, R76's headers.
- **Depends on:** `include/` on the standard library alone; `core/` on
  `include/`'s `error.h` and `types.h` (plain values), `<D>/scene/` and
  `protocol/app.h`; `api/` on `include/` and `core/`; `sys/` on `core/`,
  `<D>/shared/transport.h`, `sealed.h`, `runtime_layout.h`,
  `<solibre/paths.h>` and libc.
- **Interface:**
  - `include/solibre/toolkit/`: one header per class of
    [Toolkit API](spec.md#toolkit-api), `error.h`, `types.h` (`Size`,
    `Length` (`auto` or units), `Offset`, `Easing`, `Property`) and
    `toolkit.h`, which includes them all. Public classes carry
    `SOLIBRE_TOOLKIT_EXPORT`. Main shapes:
    - `Application`: `Connect() -> std::expected<void, Error>`, `Run() ->
      int`, `Quit(int)`, `Post(std::function<void()>)`,
      `After(std::chrono::milliseconds, std::function<void()>)`,
      `CreateWindow(title, Size, Size minimum, bool resizable) ->
      std::expected<std::reference_wrapper<Window>, Error>`.
    - `Widget`, the base of every widget, with the item setters, each
      `std::expected<void, Error>`.
    - A container's `Add`, `Insert` and `SetContent` are templates over
      `std::derived_from<Widget>` that take `std::unique_ptr<W>` and give
      `std::expected<std::reference_wrapper<W>, Error>`, calling one
      non-template call each.
    - `Error` is an `enum class` with one value per rule of
      [Tree rules](spec.md#tree-rules) and [Limits](spec.md#limits) a call
      can break, and `kNotConnected`.
  - `core/ports.h`: what `sys/` provides and tests fake. `Transport`:
    `Send(message, const SealedPixels *) -> bool`, false once the
    connection has failed, waiting while it is full (Approach). `Clock`:
    `Now()`. `Waker`: `Wake()`, from any thread. `PixelSealer`:
    `Seal(pixels, width, height) -> std::expected<std::shared_ptr<const
    SealedPixels>, Error>`. `SealedPixels` is a small abstract class
    declared here, `Descriptor() const` giving the sealed descriptor its
    subclass owns, so no transport casts; it is kept by the surface's node
    state so `Replay` sends it again.
    `Platform` holds the four and `Wait(deadline) -> Received` (every whole
    message read, and whether the connection ended), which returns at a
    message, a `Wake` or the deadline.
  - `core/platform.h`: `ConnectPlatform() -> std::expected<std::unique_ptr<
    Platform>, Error>`, declared here and defined in `sys/`, the one
    composition point; `Application::Connect` calls it.
  - `core/events.h`: the interfaces `core/` calls and `api/` implements, so
    `core/` never names a widget. `NodeEvents` (`Region(event)`,
    `Edited(text) -> std::optional<std::string>` (the amended text),
    `Submitted()`, `RowsWanted(const RowsChange &)`), held by each
    `detail::NodeState`; `WindowEvents` (`Resized(Size)`, `Close() ->
    bool`), held by each `WindowModel`; `AppEvents::DestroyWindow(window)`.
  - `core/window_model`: one window's nodes: ids (allocated when a widget
    joins the window, kept through sessions), each node's full property
    record, children order, dirty set, and its `scene::WindowCounts`.
    `Check…` calls test every rule through `scene/rules.h` alone, before a
    record changes, and give the `Error` for the `Rule` broken (R56).
    `Flush() -> messages` gives the dirty nodes' `node-add`, `set-` and
    `node-remove` messages; `Replay()` gives the whole window (R54), every
    field's `seen` back to 0.
  - `core/rows`: `RowsToChange(held rows, first, last) -> RowsChange` (the
    rows to build and the rows to drop, R42), pure.
  - `core/session`: `hello` and `join`, the held first transaction, `ping`
    to `pong` sent at once (R53), `session` n ≠ 0 to every model's `Replay`
    in one transaction (R54).
  - `core/dispatch`: each worker message to the events of the node or
    window it names: `region` to `Region` (a button's `clicked` reaches
    `OnClicked` through it), `edited` to `Edited`, its amended text sent
    with `seen` that edit's serial (R35), `submitted`, `rows-wanted`
    through `RowsToChange` to `RowsWanted`, `resized`, `close` to `Close`
    (R57).
  - `core/timers`: `After`'s queue over `Clock`, and its next deadline.
  - `core/post_queue`: `PostQueue`: `Post` appends under its mutex, then
    calls `Waker::Wake`; `Drain()` takes the list in order (R55).
  - `core/toolkit_core`: `ToolkitCore(Platform &, AppEvents &)`, the one
    owner of `Session`, `Dispatch`, `Timers` and `PostQueue`, and the
    registry of the windows' `WindowModel`s by id (each `Window` owns its
    model and registers it). `Turn(Received)`: the received messages in
    order through `Session` and `Dispatch`, then the posted functions in
    order, then the due timers, then every dirty model's `Flush` and one
    `commit` when any flushed, none otherwise (R52), then
    `AppEvents::DestroyWindow` for each window closed in the turn. `Run()
    -> int` calls `Platform::Wait` up to `NextDeadline()` and `Turn` until
    a status: `Quit`'s code, 0 once the last window has gone, 1 when the
    connection ends or a send fails (R57).
  - `api/`: the public classes over `core/`, each widget's default look and
    role ([Toolkit API](spec.md#toolkit-api),
    [Accessibility roles](spec.md#accessibility-roles)); `ProgressBar`'s
    boxes and animation. `Application` owns one `ToolkitCore` and its
    windows, and implements `AppEvents`; `Window` implements
    `WindowEvents`; each widget implements `NodeEvents` and owns its node
    state (`std::unique_ptr<detail::NodeState>`), which `WindowModel` holds
    by pointer while the widget is in the window. `List` builds and drops
    rows as each `RowsChange` says, through its row builder.
    `api/testing.h`, not installed, in `detail` and so not exported, makes
    an `Application` over a given `Platform` for tests.
  - `sys/`: `SocketTransport` (`ConnectTo` the app socket; a full socket
    waits with `poll`), `SocketPlatform` (`Wait` is `poll` over the socket
    and an `eventfd`, its timeout to the deadline, then reads every whole
    message), `EventFdWaker`, `MemfdSealer` (a sealed memfd through
    `sealed.h`), `SteadyClock`, and `ConnectPlatform`. `sys/` holds no
    rule of R52 to R57.
  - `toolkit.map`: the version script exporting `solibre::toolkit::*` and
    nothing in `detail`. `manifest.kdl` as gui-toolchain R35.

### Demo: `<A>/`

- **Job:** R4, R58, R59.
- **Interface:** `core/demo_state`: `DemoState` with `Count()`, `Click()`,
  `Echo(text) -> std::string` and `Digits(text) -> std::string` (R58's
  rules), pure. `demo_window`: `DemoWindow(Application &, Sleep)` builds
  [Demo window](spec.md#demo-window) and wires each part to `DemoState`;
  `Sleep` blocks the event loop for the freeze button, so a test can pass a
  fake. `main.cc`: `Connect`, `DemoWindow`, `Run`. `manifest.kdl`: R4's
  node.

### Vendored libraries: `vendor/libraries/<folder>/`, `src/<bundle>/`

- **Job:** R7.
- **Interface:** each library's `get.sh` through `scripts/fetch-release.sh`
  with its SHA-256; `src/<bundle>/build.mk` (ABI, options, licence words)
  and `manifest.kdl`. libunibreak builds with `configure --host`, as mtdev
  does; SheenBidi with CMake (`BUILD_SHARED_LIBS`) or, if the pinned release
  lacks it, by compiling its sources with the toolchain in its own stamp
  rule. Each also builds natively, as `freetype-native` does, for the tests.

### Bundle files: `<D>/themes/`, `<D>/startup.kdl`

- **Job:** R5, R60.
- **Interface:** `solibre.kdl` gains [Theme additions](spec.md#theme-additions);
  `startup.kdl` holds `app "org.solibre.demo"`.

### Build: the Makefile, `scripts/mkdisk.sh`

- **Job:** R3, R4, R7, R61, R62.
- **Interface:**
  - Sections for the two vendored libraries (stamps on their pins,
    fragments and the toolchain's digests), the toolkit
    (`libsolibre-toolkit.so.0`: `<K>`'s units, `<D>/scene/`, the shared
    transport, sealed memory and runtime layout and the `app` codec,
    compiled `-fPIC -fvisibility=hidden`, linked `-shared` with its soname,
    `toolkit.map` and libc++'s runpath) and the demo (linked to the
    toolkit's bundle folder, its stamp on the toolkit library's digest, so
    only what links the toolkit relinks).
  - Each vendored library is a `library_common` library, as mtdev is: its
    settings file `build/obj/settings/<name>` (its configure or CMake
    options and link flags) and its digest `build/obj/digests/<name>`
    (`<bundle>_DIGEST`), installed by `install_library` only when its
    outputs change (gui-toolchain R14, R15).
  - The worker links the two libraries; `WORKER_LINKS` gains their bundles,
    and its link depends on their digests, never their stamps. The native
    test kinds depend on the native builds' stamps, as `freetype-native`'s
    dependents do.
  - Test kinds: `worker-text` (`text_layout` and `sys/unicode` with the
    native libraries and fonts), `scene-rules`, `toolkit-core`, `toolkit-api`,
    `toolkit-sys`, `demo-core` and `demo-render` (the demo, the toolkit
    through `api/testing.h` over a loopback `Platform` that hands its sends
    to the worker's core and returns the worker's messages from `Wait`, and
    the worker's core and render, for the demo's reference cases).
  - `STAGE_EDITION` stages [Edition layout](spec.md#edition-layout)
    through the paths helpers; `update-references` also runs `demo-render`.

### Smoke test: `scripts/smoke-display.sh`, `scripts/smoke-windows.sh`

- **Job:** R71, Q3 to Q5.
- **Interface:** each row of [Smoke test](spec.md#smoke-test) is a step
  function in table order. `smoke::demo_box <name>` reads
  `demo-boxes.txt` and adds the window's place from `core/windows`.
  `tools/imagecmp` gains `--ignore <x,y,w,h>` and `--only <x,y,w,h>`, for
  the `progress` and `digits` boxes. With `UPDATE_REFERENCES=1`, a row whose
  window has a focused field waits until 10 seconds after its last input
  before its screendumps (R28).

### Gates and tests

- **Job:** [Testing](#testing), [Boundary rules](#boundary-rules), Q1, Q2,
  Q6, Q7.
- **Interface:**
  - `scripts/check`: its new rules and `# No guide` lines (the manifests,
    the theme, `toolkit.map`, `tests/*/unicode/*.txt`); `CXX_FOLDERS` gains
    `<K>`, `<A>`, `tests/org.solibre.toolkit` and `tests/org.solibre.demo`,
    and each of those four folders gets a `.clang-format` relative symlink
    to `src/org.solibre.udev/.clang-format` (gui-toolchain's rule).
    `cxx_lint` gives the display worker's group, its tests included, the
    native libunibreak and SheenBidi include folders beside `text_flags`'
    FreeType and HarfBuzz ones, through `_print-text-includes`, so
    `<W>/sys/unicode.cc` and the `worker-text` tests stay in the native
    checks.
  - `.clang-tidy`'s `HeaderFilterRegex` gains `toolkit` and `demo`.
  - `scripts/audit`: two new fuzz harnesses,
    `tests/org.solibre.display/fuzz/fuzz_text_layout.cc` and
    `fuzz_property_values.cc`, with corpora; Mull subjects for the new
    code; jscpd and lizard over it, which their whole-tree runs already
    give.
  - `gcovr.cfg` adds both bundles; the opengrep path rule covers `<K>` and
    `<A>`.

### Documents

- **Job:** R1, R2, R64, R66, R68, R76.
- **Interface:** `docs/architecture/gui.md` (R1 is commit `14b684e`; R2 at
  the end); the earlier specs' `Now:` lines and change log rows (R68), each
  in the commit of the part it describes; the README; the three bundles'
  `docs/` pages and `docs/README.md`'s entries, its Specs list also
  gaining the missing `scene-workers` and `seat-helper-split`, so it links
  every spec folder (config-server R78);
  `<K>/docs/Doxyfile` over `<K>/include/solibre/toolkit/`, excluding
  `solibre::toolkit::detail`, with config-server's settings.

## Boundary types

- **App to worker:** `app::FromApp` decoded at the worker's edge, then
  `SceneTrees`' `Node`; property strings parsed by `scene/values` at
  `Apply` and resolved against the theme at `Resolve`.
- **Worker's text:** UTF-8 into `UnicodeText` (byte-indexed breaks, levels
  and runs) and `TextShaper` (`ShapedRun`s), into a `TextLayout`; no
  library type crosses `<W>/sys/unicode` or `<D>/text/`.
- **Worker's frame:** `Layout` (units), then `ResolvedFrame` (units and
  device pixels, resolved colours), then `DrawList` and `Region`.
- **Core input:** libinput and xkbcommon values become `InputEvent`s in
  `<C>/devices/`; scroll amounts become points there.
- **Toolkit:** public types (`Size`, `Length`, `Offset`, `Error`) in
  `include/`; `api/` converts them to `core/`'s property records, and
  `core/` to `protocol::app` messages. No `protocol::` or
  `solibre::display` name appears in a public header.
- **Processes:** `start-app`'s `program` becomes `Program` in
  `Processes::Handle`.

## Flows

- **Starting the demo** (R4 to R6): `ReadStartupFile` gives the `app` entry;
  `StartupQueue` gives its turn; `CoreOutput::StartApp` sends `start-app`
  (`demo`, empty title) through `ProcessQueue`; `Processes` checks it and
  `ProcessTable` starts the demo as `app`; an error reply prints `cannot
  start the demo`. The demo connects, and the handoff runs as before.
- **Commit to screen** (R11 to R19, R43 to R46, R52): the toolkit's loop
  ends a turn with `Flush` and `commit`; `SceneTrees::Commit` →
  `WindowScene::OnCommit` (the `Animator` starts transitions from what was
  shown; layout and text are marked stale; `RowsTracker` may want rows) →
  at the window's next `ReadyAt` with a released buffer: `LayOut`, `Lay`,
  `Resolve`, `Diff`, `DrawFrame` → `frame` with `draw-time`. The core
  composites it and counts its time.
- **A button** (R20, R21, R25, R43): `pointer` press → `Interaction` sets
  `pressed` → the state colour track moves over `motion.state` → frames;
  `region` `pressed` → `AppOutbox`; `Worker` → `PingWatch::AfterSend` →
`ping` → `AppOutbox` → `Taken` once the connection takes it. Release →
  `released`, `clicked` → `ToolkitCore::Turn` → `Dispatch` → the button's
  `NodeEvents::Region` → its `OnClicked` → the turn's transaction.
- **Typing** (R26, R28 to R36): `key` (repeats from `KeyRepeat`) →
  `Interaction`'s edit effect → `WindowScene` applies it through the
  field's `FieldEditor` → `ApplyEdit` (serial) → the next frame → `edited`
  through `AppOutbox`. The toolkit's `Dispatch` calls the field's `Edited`,
  which calls `OnEdited`; an amended text goes back as `set-field` with
  `seen` that serial.
- **Scrolling** (R37 to R42, R72 to R75): libinput's event → `Scroll` →
  `scroll` to the window under the pointer → `Interaction` picks the
  innermost scroller that can move, or the bar under the pointer →
  `Scroller` → frames while it animates; a list's new range →
  `rows-wanted` → `RowsToChange` → `List` builds and drops the rows it
  names.
- **Resizing** (R47, R50): a press in a resize band → the router's resize
  grab → `WindowStack::Resize` → `resize` when none is outstanding (one
  the connection didn't take is sent at the next turn) → the
  worker's `WindowScene::Resize` lays out again; `MakeBuffer` at the new
  size → `resized`, `buffer`s, `frame` → the core shows it and releases the
  old buffers; the worker drops them and sends the app `resized`.
- **Not responding** (R48, R49): a ping, sent or kept by `AppOutbox`,
  unanswered for 5 seconds from when it was due →
  `not-responding` → the core marks the windows, the record and the line;
  everything in the worker goes on. The pong → `responding`.
- **A new worker** (R54): scene-workers' crash flow; `session n` → the
  toolkit's `Replay` in one transaction.

## State and concurrency

- **Worker:** single-threaded. `Worker` owns `SceneTrees`, the
  `TextLayouter` (its cache bounded by the windows' text), one
  `WindowScene` and `WindowBuffers` per window, `AppOutbox` and `PingWatch`.
  A `WindowScene` owns its window's live state; the tree owns the
  committed properties, field texts and their serials, and the animation
  specs, so `Animator` holds only timing. No state is shared between
  windows but the theme and the text cache. The `TextLayouter` lives as
  long as one theme's fonts: a theme or scale change replaces it, dropping
  its cache, and marks every window's layout and text stale.
- **Core:** single-threaded. `DisplayModel` also owns `KeyRepeat`;
  `WorkerState` owns each window's `ResizeState` (outstanding or due, and
  the size last sent) and the not-responding flag; `WindowStack` owns
  sizes, the wanted size included, and minimums.
- **Toolkit:** the thread that calls `Run` owns every widget, window and
  model (R55). `PostQueue`'s list is guarded by its mutex, the one lock;
  `Post` locks, appends, unlocks and calls `Waker::Wake`, and each turn
  drains it. `Application` owns its `ToolkitCore` and windows; widgets are
  owned by their parents, each `WindowModel` by its `Window`.
  `ToolkitCore` holds the models, and each model its node states, by
  pointer, removed in the owner's destructor; `ToolkitCore` decides when a
  closed window goes and `Application` destroys it.
- **Demo:** `DemoState` is owned by `DemoWindow`, owned by `main`.

## Errors

- **Worker:** a version 2 rule broken by the app is a protocol error,
  printed as `display-worker: app: <problem>`, exit 2; the core's, exit 1;
  a font failure as now.
- **Core:** a worker breaking a new Limits row is `worker <pid>: <problem>`
  and `SIGKILL`, as now; an error reply to `start-app` prints its
  Messages line and carries on.
- **Process helper:** `EINVAL` and `ENOENT` replies.
- **Toolkit:** `Error` values from every call that can break a rule, with
  nothing changed; `Run`'s status (R57). It never prints or exits.
- **Demo:** `main` returns 1 when `Connect` fails, else `Run`'s status.

## Dependencies

- **libunibreak and SheenBidi** (R7), the user's decision; nothing else
  new. Doxygen, FreeType, HarfBuzz, libinput and xkbcommon are already
  pinned.
- **Guides:** the brief's. KDL, linker scripts and Unicode data have none,
  and go on the `# No guide` lines (Q7).

## Testing

- **Gate (native, under ASan and UBSan, and again for coverage):**
  - `worker-core`: one test per module, against a fake `WorkerOutput`
    (fake clock), a fake `TextShaper` and a fake `UnicodeText`: CSS
    flexbox cases for `layout` (each `justify`, `align`, grow, shrink,
    min and max, gaps, padding, `none`), offsets in both forms (a
    percentage's animation across a resize with no commit), `ProgressBar`'s
    right edge at both sizes, `motion` on a fake clock, `scroller` (R38 to
    R40, R72 to R75), `field_editor` (Field keys, R30 to R33, R35), `focus`,
    `interaction`, `rows`, `frame` (damage frames match full redraws),
    `app_outbox` (a `ping` kept while the connection is full, sent first
    when writable), `ping` (a kept ping's 5 seconds, and the pong after it
    is taken), `window_buffers` and `worker` (a theme change rebuilds the
    `TextLayouter` and lays every window out again).
  - `scene-rules` (new kind): each predicate of `rules.h` and
    `WindowCounts` at and past each bound, shared by both callers.
  - `worker-text`: `LineBreakTest.txt` and `BidiCharacterTest.txt`, committed
    under `tests/org.solibre.display/unicode/` at the Unicode versions the
    pinned libraries implement, through `Lay` and `UnicodeText`; fallback,
    ellipsis and emoji advances with the shipped fonts.
  - `worker-render`, `demo-render`: [Reference cases](spec.md#reference-cases);
    `demo scale 2` writes `demo-boxes.txt` and checks the list's height.
  - `worker-sys`, `worker-sandboxed`: the loop's timeout and writable
    watch; the sandboxed session also resizes (new memfds), lays out text
    with fallback faces and reads the clock, with no `SIGSYS`.
  - `display-core`: `key_repeat`, `windows` (R47's bounds), `router`
    (resize grab, scroll, cursor), `cursors`, `decorations`, `workers` (each
    new Limits row; a `resize` the connection didn't take sent at the next
    turn with the newest size), `frame_stats`, `window_record`, `startup` (R5) and
    `display_model`, against fake workers.
  - `process-helper-core`: R6's four cases.
  - `toolkit-core`: `ToolkitCore` over fake ports and fake events: R52's
    one `commit` per turn and none when nothing changed, R53, R54, R55's
    order (posts from another thread), R57's three statuses; `rows`,
    `dispatch`, `window_model`.
  - `toolkit-api`: through `include/`, `api/testing.h` and the
    `core/ports.h` it fakes, over fake ports: R51, R56 (every `Error`),
    `List`'s rows, `Image`'s sealed pixels replayed. It links the
    toolkit's objects (`core/`, `api/`, `sys/`), not the `.so`.
  - `toolkit-sys`: `SocketPlatform`'s wait (message, wake, deadline), a
    wake from another thread, a full socket, `MemfdSealer`'s seals.
  - `demo-core`.
  - `tests/protogen/`: struct fields; `display-protocol`: version 2's
    codecs.
  - bats: `edition_image.bats` (R61, R4's manifest parsed with
    `tools.kdlnodes`, `NEEDED` and `RUNPATH`), `make_noop_build.bats` and
    `component_rebuilds.bats` (R62), `check_docs.bats`, `check_lines.bats`
    for the new rules, `smoke_test.bats`.
- **Audit:** the decoders' harnesses over version 2 seeds, the two new
  harnesses (Q2), Mull and gcovr over the new code (Q1), the edge lint and
  the smoke test (Q3 to Q5).
- **Left out of the floor (Q1):** `<A>/main.cc`, `<K>/sys/` calls that only
  QEMU reaches, and as before.
- **Line estimates (Q6):** the process helper about +18 lines, to about
  1,987 of 2,000; the device helper none (no line enters `<D>/shared/` or
  `<D>/helper-common/`, which both count).
- **To prove in the spike** (risks first):
  1. **Q4's frame budget** under QEMU at scale 2: the demo's full frame
     (text with fallback, the list) under 150 ms at p95, and the progress
     bar's and caret's partial frames under 33 ms.
  2. **The two libraries:** each builds with the toolchain as a shared
     library, with the sonames the spec gives (`libunibreak.so.6`,
     `libSheenBidi.so.2`, from memory) and only musl `NEEDED`; the worker
     alone links them; the conformance files pass, any case skipped named
     with its reason. A different soname is a spec change.
  3. **The sandbox:** `worker-sandboxed` with resizes, fallback faces,
     the clock and `epoll` timeouts; the calls it adds, if any.
  4. **The toolkit as a shared library:** exported C++ classes with
     `-fno-rtti` and `-fno-exceptions`, hidden internals, and the demo
     linking it by `RUNPATH`.
  5. **The freeze rows and Q5:** the not-responding mark within 8 seconds
     of the press, and boot 2's added time inside console-shell Q1.
  6. Also: libinput's v120 and finger stop events in the pinned release;
     `xkb_keymap_key_repeats`; the process helper's count; the list's
     height at 560 × 640.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Documents (`14b684e`) |
| R2 | Documents |
| R3 | Toolkit, Build |
| R4 | Demo, Build, Gates and tests (`edition_image.bats`) |
| R5 | Display core (`startup`, `display_model`), Bundle files |
| R6 | Process helper, Schemas, Display core (`process_queue`, `display_model`), Display core edges (`process_client`) |
| R7 | Vendored libraries, Scene worker edges (`unicode`), Build |
| R8 | Schemas and generator, Scene worker core, Display core, Process helper, Toolkit (`session`) |
| R9 | Test client |
| R10 | Scene rules (`rules`, `limits`), Scene worker core (`scene_tree`) |
| R11 | Scene worker core (`window_scene`, `layout`, `frame`) |
| R12 | Scene worker core (`layout`) |
| R13 | Scene worker core (`layout`, `text_layout`) |
| R14 | Scene worker core (`frame`) |
| R15 | Scene worker core (`frame`, `scene_draw`) |
| R16 | Scene worker core (`text_layout`, `unicode`), Scene worker edges (`unicode`) |
| R17 | Scene worker core (`text_layout`) |
| R18 | Scene worker core (`text_layout`, `unicode`), Scene worker edges (`unicode`) |
| R19 | Scene worker core (`text_layout`, `unicode` `Scripts`), Scene worker edges (`unicode`), Drawing, text and render (`glyphs`, `fonts`, `theme`) |
| R20 | Scene worker core (`tokens`, `interaction`, `frame`) |
| R21 | Scene worker core (`interaction`) |
| R22 | Scene worker core (`interaction`, `focus`) |
| R23 | Scene worker core (`focus`, `interaction`) |
| R24 | Scene worker core (`frame`) |
| R25 | Scene worker core (`interaction`) |
| R26 | Scene worker core (`interaction`) |
| R27 | Scene rules (`rules`), Scene worker core (`scene_tree`), Toolkit (`api`) |
| R28 | Scene worker core (`field_editor`, `frame`) |
| R29 | Scene worker core (`field_editor`, `frame`) |
| R30 | Scene worker core (`field_editor`) |
| R31 | Scene worker core (`field_editor`, `interaction`) |
| R32 | Scene worker core (`field_editor`, `text_layout`) |
| R33 | Scene worker core (`field_editor`) |
| R34 | Scene worker core (`scene_tree`, `app_outbox`, `worker`), Scene worker edges (`loop`, `output`) |
| R35 | Scene worker core (`scene_tree`), Toolkit (`dispatch`) |
| R36 | Display core (`key_repeat`, `display_model`), Display core edges (`keymap`) |
| R37 | Display core (`router`), Display core edges (`input`) |
| R38 | Scene worker core (`scroller`, `interaction`) |
| R39 | Scene worker core (`scroller`) |
| R40 | Scene worker core (`scroller`, `frame`) |
| R41 | Scene worker core (`interaction`, `scroller`) |
| R42 | Scene worker core (`rows`, `app_outbox`, `frame`), Toolkit (`rows`, `dispatch`, `api` `List`) |
| R43 | Scene worker core (`motion`) |
| R44 | Scene worker core (`motion`, `scene_tree`) |
| R45 | Scene worker core (`motion`) |
| R46 | Scene worker core (`window_buffers`, `window_scene`, `worker`), Scene worker edges (`loop`) |
| R47 | Display core (`windows`, `router`, `workers`, `decorations`, `display_model`), Display core edges (`sys` `Send`), Scene worker core (`window_scene`, `window_buffers`, `app_outbox`) |
| R48 | Scene worker core (`ping`, `app_outbox`), Display core (`workers`, `decorations`, `window_record`, `display_model`, `messages`) |
| R49 | Scene worker core (`window_scene`) |
| R50 | Display core (`cursors`, `session`, `router`), Scene worker core (`interaction`) |
| R51 | Toolkit (`include`, `api`, `window_model`) |
| R52 | Toolkit (`window_model`, `toolkit_core`) |
| R53 | Toolkit (`session`, `toolkit_core`) |
| R54 | Toolkit (`window_model` `Replay`, `session`, `ports` `PixelSealer`) |
| R55 | Toolkit (`post_queue`, `toolkit_core`, `sys` `EventFdWaker`) |
| R56 | Toolkit (`window_model`), Scene rules (`rules`), Scene worker core (`scene_tree`) |
| R57 | Toolkit (`dispatch`, `events`, `toolkit_core`) |
| R58 | Demo |
| R59 | Demo, Boundary rules (`demo-include`) |
| R60 | Bundle files, Drawing, text and render (`theme`) |
| R61 | Build, Gates and tests (`edition_image.bats`) |
| R62 | Build (the libraries' digests), Gates and tests (`make_noop_build.bats`, `component_rebuilds.bats`) |
| R63 | Bundle files (`startup.kdl`), Demo, Scene worker, Display core |
| R64 | Documents |
| R65 | Test client, Smoke test |
| R66 | Documents |
| R67 | Boundary rules, Build |
| R68 | Documents |
| R69 | Gates and tests, Testing |
| R70 | Gates and tests (`worker-render`, `demo-render`), Build (`update-references`) |
| R71 | Smoke test, `tools/imagecmp` |
| R72 | Scene worker core (`scroller`, `frame`, `motion`) |
| R73 | Scene worker core (`interaction`) |
| R74 | Scene worker core (`scroller`, `interaction`) |
| R75 | Scene worker core (`scroller`) |
| R76 | Documents (`Doxyfile`), Gates and tests (`check_docs.bats`) |
| Q1 | Gates and tests (Mull, gcovr, sanitizers), Testing |
| Q2 | Schemas and generator, Scene rules (`values`), Gates and tests (fuzz) |
| Q3 | Smoke test |
| Q4 | Smoke test, Display core (`frame_stats`), Scene worker core (`worker`) |
| Q5 | Smoke test |
| Q6 | Process helper, Gates and tests (`helper sizes`) |
| Q7 | Gates and tests |

## Boundary rules

Each is a `check-lines.sh` rule run by `scripts/check` unless it says
otherwise; the earlier rules stand.

- **Scene rules are pure** (`scene-include`, new, over `<D>/scene/`):
  standard headers, `protocol/app.h` and its own files.
- **Program cores** (`program-core-include`): `<W>/core/` may also name
  `scene/…`. `worker-escape` allows `scene/`.
- **Only the worker's Unicode edge sees the libraries** (`unicode-include`,
  new): libunibreak's and SheenBidi's headers appear only in
  `<W>/sys/unicode.cc`; the Makefile links them into `display-worker` and
  its test kinds alone.
- **The toolkit's public headers are self-contained**
  (`toolkit-public-include`, new, over `<K>/include/`): only standard
  headers and `<solibre/toolkit/…>`, and no `protocol::` or
  `solibre::display` name.
- **The toolkit's layers** (`toolkit-escape`, new): `core/` names only its
  own files, `<solibre/toolkit/error.h>`, `<solibre/toolkit/types.h>`,
  `scene/…` and `protocol/app.h`; `api/` adds `include/` and `core/`;
  `sys/` adds `core/`, the three shared headers and `<solibre/paths.h>`;
  `core/` never names `api/` or `sys/`, and `sys/` never `api/`, with no
  exception: `api/` reaches `sys/` only through `core/platform.h`'s
  `ConnectPlatform`, which `sys/` defines. `cxx-system-include` allows
  system headers in `<K>/sys/` alone.
- **The demo uses only the public API** (`demo-include`, new, R59): `<A>/`
  names only standard headers, `<solibre/toolkit/…>` and its own `core/`;
  `<A>/core/` only standard headers.
- **Each program speaks only its interfaces** (`program-protocol`): `<K>/`
  names only `protocol/app.h`.
- **No Wayland or X11** (`no-foreign-display`, new, R67): no `wayland`,
  `X11` or `xcb` include in `<K>/` or `<A>/`.
- **Links** (audit, `edition_image.bats`): the toolkit `NEEDED` only
  `libc.so` and `libc++.so.1`; the demo those and the toolkit; each
  vendored library only `libc.so`; `display-core` and both helpers gain no
  `NEEDED` entry (R67).
- **No exceptions:** every new C++ unit builds with `-fno-exceptions`, as
  the toolchain's flags give.
- **The helpers stay small** (Q6): `helper sizes` at 2,000, unchanged.
- **No path literal:** the opengrep rule covers `<K>/` and `<A>/`.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
