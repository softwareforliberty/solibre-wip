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

`<D>` is `src/services/org.solibre.display`; `<W>`, `<C>`, `<PH>` and `<T>` are its
`display-worker/`, `display-core/`, `process-helper/` and `test-client/`;
`<K>` is `src/libraries/org.solibre.toolkit`; `<A>` is `src/applications/org.solibre.demo`.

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
whose every turn ends by flushing the dirty nodes as one transaction, or several when removals take it past 4,096 changes (R52).
The public classes (`api/`) are retained widget objects over that model,
reached from `core/` only through the event interfaces `core/` declares;
`sys/` implements `core/`'s ports: the socket, the clock, the `eventfd`
wake, sealed pixels and the `poll` wait. The demo is a view over a pure
`DemoState`.

Decisions, each with what wasn't chosen:

- **Damage by diffing resolved frames.** Not chosen: marking damage at each
  source of change, which spreads one rule over commit, state, animation,
  scroll and caret code. The spike built that alternative (a `ViewState`
  beside the tree, damage worked out in four places, hit tests against
  committed boxes) and confirmed why it wasn't chosen.
- **Unattended decision:** `set-field` carries the whole `container`
  struct; the worker ignores its `clip`, a field being always clipped, and
  the toolkit sends it true. Not chosen: a second struct without `clip`;
  the container's fields written out in `set-field`.
- **Unattended decision:** a struct field takes a `default=` in the
  schema, which the generated struct's member uses (`width` and `height`
  −1, `shrink` 1, `opacity` 255), so no producer sets the wire defaults by
  hand. Not chosen: each producer setting them, which in the spike left a
  missed one a zero-width, transparent node.
- **Unattended decision:** the ping is event-driven (spec R48, R53): no
  timer but the outstanding ping's 5 seconds, so R46's idle worker holds.
  Not chosen: a 5-second ping timer while the app has windows.
- **Unattended decision:** the item's `max-width` and `max-height` start at
  -1 (`none`) in the schema, as `width` and `height` do, since 0 would be a
  maximum of nothing. An empty `offset-x`, `offset-y`, `gap` or padding
  string in a `set-` message is the property's default, 0: the tree maps it
  before `scene/values` parses, whose parsers still refuse an empty one. A
  `role` is empty or an accessibility role (R27), `scene/rules.h`'s
  `CheckRole`. Not chosen: a string `default=`, which the generator refuses;
  an empty string being a protocol error, which every producer would then
  have to avoid on every unset property.
- **Unattended decision:** until the later entries of this build, the worker
  lays out only `none` placement (rows and columns place as `none`, a padding
  that names a token counts as 0, a text or field's `auto` size is 0 by 0),
  a `CommitResult` names what changed in each node by four flags (structure,
  layout, paint, text) and whether its clip changed, not by boxes, and the
  worker's damage is each changed node's box before and after the commit, the
  boxes below a node whose clip changed, and every box that moved between the
  two layouts. `Resolve` and `Diff` replace that damage in the worker's
  drawing batch. A frame's `draw-time` runs from the start of its drawing, not of its
  layout, until the layout moves into the frame's work.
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
- **The demo's two button rows fit the minimum width.** `Count`, its
  label and `Disabled` take about 280 units, and `Freeze for 10 seconds`
  about 190, inside the 312 units of the minimum width; the `demo narrow`
  case fails if a row's content passes its box.
- **The docs step needs no change.** In a Bash `case` pattern `*` matches
  `/`, so `scripts/check`'s `src/*/*/*.h` already matches
  `src/libraries/org.solibre.toolkit/include/solibre/toolkit/widget.h`, and
  `scripts/docs.sh` already finds `src/*/*/docs/Doxyfile`. A `check_docs.bats`
  case pins it. Not chosen: widening the pattern.
- **The list's height is checked, not forced.** At 560 × 640 the parts above
  the list take about 356 units, leaving it about 236 (472 pixels at scale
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
    the four paddings), used inline by the `set-` messages (`set-field`
    with the whole `container`, Approach); enums for `direction`, `justify`, `align`,
    `align-self`, `text-wrap` (`Wrap` is a name the generator reserves),
    `overflow`, `property`, `easing`, `scroll-source`,
    `cursor-shape` and `app-program`. Every box's `direction` starts at
    `none`, so version 1's trees lay out as they did. `node-add` gains
    `before`.
  - An inline struct field is `field "<name>" "struct" of="<struct>"`, in a
    message only (a struct holds no struct), and any field may take
    `default=`. Unattended decision: `default=` takes an integer inside the
    field's range, a bool or an enum's label, each the member's initial
    value; a string, list, descriptor or struct field takes none, since the
    schemas need none and a default there would be a second way to say
    "empty".
  - `model.py` gains `StructType`; `schema.py` checks a struct field names a
    declared struct and that no struct holds itself; `layout.py` counts its
    fields in place; `render.py` encodes and decodes it in place and gives
    each member its `default=`.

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
    `CheckRowsAgainst(rows, highest held row)`, `CheckBefore(before,
    parent kind, is a child)`, `CheckItem(item)` (each
    `max-` against its `min-`) and `CheckFieldText(text, max_length)`.
    `WindowCounts` (nodes, text bytes, transitions and running animations)
    checks each change against `limits.h`. `Rule` has one value per rule,
    and `Describe(Rule)` gives the worker's problem text.
    `IsAccessibilityRole(name)` is R27's check. Every version 2 row is a
    predicate here, with its test, before the worker or the toolkit uses
    it.
  - `values.h`: `ParseOffset`, `ParseSpacing`, `ParseDuration`,
    `ParseColourValue` and `ParseAnimated(property, text)`, each
    `std::expected<Value, std::string>`, over one `ParseDecimal` that
    takes only the spec's Decimal, so every number it gives is finite and
    in range; a token or role name is kept as a name for the worker to
    resolve. Unattended decisions: `ParseColourValue` gives a
    `ColourValue` and never fails, since [Tokens](spec.md#tokens) step 4
    resolves any other text to a transparent colour; `ParseAnimated` takes
    an `AnimatedKind` (colour, opacity, offsets) and the worker maps each
    `property` to it; a spacing or duration that is neither a name
    (`[a-z][a-z0-9.-]*`) nor a Decimal in range is an error, an empty one
    included; `ParseDecimal` refuses text over 64 bytes.
  - The rules take the scene's own `Kind`, `ItemBounds` (a `max-` of
    `kNoMaximum`, -1, being `none`) and plain numbers, not the generated
    types, so `rules.h` needs no schema change to be written first: the
    worker and the toolkit map their kinds and `item`s onto them.

### Drawing, text and render: `<D>/drawing/`, `<D>/text/`, `<D>/render/`

- **Job:** R19's shaping and fallback, R24's ring and R72's rounded thumb
  (existing rounded commands), opacity, the new theme rules (R60).
- **Interface:**
  - `glyphs.h`: `TextShaper` gains `ShapeRun(FaceRef, text, Direction,
    Script) -> ShapedRun` (glyphs with their cluster byte offsets and
    advances), `Covers(FaceRef, char32_t) -> bool` and `Metrics(FontId)`.
    `Script` is an ISO 15924 tag, which `Fonts` maps to HarfBuzz's. `FaceRef {FontId token; std::optional<std::size_t>
    fallback;}`: a fallback is sized and weighted as the token. `Shape`
    stays for the core. `TextShaper` also has `FallbackCount()`, so the
    layouter knows how many fallbacks to try.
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
    kind's properties: the app's properties, parsed, and a field's text and
    serial, nothing laid out and no worker state. `Apply` takes version 2's
    messages, `set-transition`, `animate` and `stop-animation` among them
    (counted as changes), and the new
    [Tree rules](spec.md#tree-rules) and Limits rows through `scene/`,
    parsing every string-typed value through `scene/values` once, a
    failure being a protocol error. Children keep the order `before`
    gives.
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
    each a word or not), `Bidi(paragraph, BaseDirection) -> BidiParagraph`
    (base level, a level per byte before L1, and the edge's own paragraph
    state; the worker passes auto, the conformance tests each direction),
    `Reorder(paragraph, line) -> visual runs` (through the library's line,
    so UAX #9's L1 and L2 apply) and
    `Scripts(text)` (a `Script` per byte, common and inherited characters
    resolved as SheenBidi's script locator resolves them), the inputs of
    run itemisation.
  - `text_layout`: `TextLayouter(TextShaper &, UnicodeText &)`, which
    `Worker` builds after each successful `UseTheme`, over that theme's
    shaper, and shares between its windows; until the first theme there is
    none, and no window is laid out. `Lay(const TextSpec &, width) ->
    std::shared_ptr<const TextLayout>` applies R16 to R19 and caches by spec
    and width, keyed by a struct of the spec's fields and bounded with
    least-recently-used eviction; `MaxContent(spec)` serves R13. It shapes
    each run once (`ShapeRun`, keeping clusters), and line filling, the cut
    between graphemes, caret x and `HitTest` use the clusters' advances as
    prefix sums, so laying out one text is linear in its length and keeps
    kerning across spaces. A `TextLayout` holds its lines
    (visual runs of `GlyphRun`s, baselines, widths) and, for a field, each
    grapheme boundary's caret x, `HitTest(x)` and the word segments; each
    line is aligned by its own paragraph's base direction. The layouter
    works in device pixels (`Lay`'s width, the lines, the caret's x and
    `MaxContent`'s `TextExtent`); `LayOut` converts by `Scale()`. Its
    paragraph analysis (graphemes, faces, items, shaped runs, positions and
    a line's pieces) is `text_paragraph`, internal to it.
  - `layout`: `LayOut(const Tree &, SizeD, const Theme &, TextLayouter &) ->
    Layout` (the theme gives the spacing tokens and fonts): R12's
    flexbox for `row` and `column`, R12's placement for `none`, R13's
    content sizes, scroll content and list rows. `Layout::Box(node)` is in
    logical units before offsets; `ResolveOffset(offset, node)` turns a
    percentage into units against the parent's box less padding, at each
    layout. Lengths are `double`, each box relative to its scroll or list
    content, until `Resolve`. Each node's content size is computed once per
    pass and width (a per-pass memo), each child's size passed on between
    the flex steps, so a pass is linear in the nodes. A `Layout` holds a
    `Placement` for each node in tree order (id, parent's place, box, and the
    parent's box less padding that a percentage offset is a share of), and
    `ChangedFrom(before)` reports the nodes whose box changed.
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
    `NextBlink(now)` are R28's timing. `TextChanged()` puts the caret at
    the end and clears the selection when a commit changes the text (R35);
    caret and anchor are always grapheme boundaries, asserted at each
    change.
  - `focus`: `NextFocusable`, `PreviousFocusable`, `FirstField` and
    `StillFocusable` over the tree (R23).
  - `interaction`: `Interaction`, one per window: hover, press and its grab,
    the bar band's precedence (R73), modifiers, focus. `OnPointer`, `OnKey`
    and `OnScroll` take the event and the last `ResolvedFrame` and give
    `Effects`: app messages (`region`, `key`, `submitted`), edits, scroller
    calls, focus moves (with R41's scroll into view), the cursor shape
    (R50) and whether to redraw. It calls no `FieldEditor` or `Scroller`
    and never takes `SceneTrees`; `WindowScene` applies the edits and
    scroller calls. A press's grab routes its motion and release before the
    bar band's precedence (R73). It keeps the window's keyboard focus (R20's
    `focus`), a key press of a button keyed by keycode (R25), and the
    keycodes it took, so their repeats and releases are taken too (R26).
    `States(node)` gives
    a control's states (R20, R21, R25, R26). It replaces `RegionTracker`,
    giving `region` nodes' events too (scene-workers R29), so
    `core/regions.{h,cc}` and `test_regions.cc` go.
  - `frame`: `Resolve(const FrameInputs &, ResolvedFrame &)` (R14's
    rounding, R15's clips, R20, R24, R28, R29, R40, R42's placeholders,
    R72, opacity, offsets) and `Diff(previous, next) -> Region`. A
    `ResolvedNode` keeps its box in units and in device pixels, so
    `Interaction` hit-tests what is shown. A `ResolvedFrame` is a flat
    vector in tree order, reused between frames; a node holds plain values
    and a shared pointer to its `TextLayout`, so `Resolve` copies no string
    and `Diff` walks the two vectors in step. `Resolve` turns `double`
    units into device pixels with one saturating conversion, clamped to
    ±2^24, and a node wholly outside the content box is marked not drawn.
  - `scene_draw`: `DrawFrame(DrawList &, const ResolvedFrame &, const
    Region &)`, replacing `DrawWindow`, emits only the nodes whose device
    bounds meet the damage; `BufferSize` and `DeviceBounds` stay.
  - `window_scene`: `WindowScene` (built over the window's committed `Tree`,
    given again at each `OnCommit`), one window's live model, owning its
    `Layout`, `Animator`, `Interaction`, `FieldEditor`s, `Scroller`s,
    `RowsTracker`s and last `ResolvedFrame`. `OnCommit`, `OnPointer`,
    `OnKey`, `OnScroll`, `OnFocus`, `Resize(size)`, `SetVariant`,
    `OnTime(now)`, `NextDeadline()`, `WantsFrame(now)`, `Frame(now, Styling)
    -> Region` (lays out and resolves, giving the damage against the frame
    before), `Draw(DrawList &, Region)` (the last frame within the buffer
    slot's own damage, which differs from that damage) and `TakeEvents()` (app messages, edits, cursor
    changes). When a commit removes a node, it drops the node's scroller,
    editor, rows tracker, hover, press, grab and focus with it, so no
    deadline or map outlives its node.
  - `app_outbox`: `AppOutbox`: messages to the app in order; while the
    connection is full it keeps only the newest `edited` per field,
    `rows-wanted` per list and `resized` per window, and one due `ping`,
    which it sends first at `OnAppWritable`; it drops others as
    scene-workers R6 does (R34, R42, R47, R48). It reports the serial of
    each ping the connection took, at once or at `OnAppWritable`, and
    never names `PingWatch`.
  - `ping`: `PingWatch`: `AfterEvent(now, sent_to_app) ->
    std::optional<serial>` (R48's rule: an event that sent the app a
    message makes a ping due; it is given at once while none is
    outstanding, else kept as due), `Taken(serial)`, `Pong(serial, now) ->
    std::expected<PongResult, std::string>` (whether it ends not
    responding, and the due ping to send now, if any; a pong of no taken
    outstanding ping is a protocol error), `OnTime(now) -> bool` (became
    not responding), `AppGone()` (ends the watch) and `Deadline()`, the
    outstanding ping's 5 seconds only. A kept ping is never dropped, so an
    app that reads again always gets it and can end its mark.
  - `window_buffers`: after `resized`, the old-size buffers are retiring,
    each recorded with its window: one released is dropped at once, one
    held when the core releases it, and all of a window's when it goes
    (Limits). `ReadyAt(now)` holds frames 16 ms apart (R46).
  - `worker_output`: gains `Now()`, pure virtual, `ToApp` reporting whether
    the connection took the message, and the new `ToCoreMessage`s.
  - `worker`: `Worker(WorkerOutput &, UnicodeText &)` gains `OnTime()`,
    `NextDeadline()`, `WantsAppWritable()` and `OnAppWritable()`. It holds
    one `WindowScene` and one `WindowBuffers` per window and no other
    per-window map. It alone
    sequences the ping: at the end of each event it calls
    `PingWatch::AfterEvent` with whether the event gave `AppOutbox` any
    app message, sent, kept or dropped, passes any ping to `AppOutbox` after them, does the same with
    the due ping a `Pong` gives, and calls `Taken` with each serial
    `AppOutbox` reports. Once the app is gone it sends nothing to it, but
    every window's interaction goes on (R49). After each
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
    constructor, before the sandbox; it makes no warm-up analysis. Line
    breaks pass `lang` `-strict`, UAX #14's default for CJ, since
    libunibreak's default is its loose tailoring. A null result from
    SheenBidi is checked before it is wrapped.
  - **Unattended decision:** a text or line the edge could not analyse (a null
    from SheenBidi, or a line outside its paragraph) gives a neutral result,
    never a partial one: `Bidi` returns level 0 for every byte and no `state`,
    `Reorder` of a paragraph with no `state` gives no runs, and `Scripts`
    gives tag 0, no script. `BidiParagraph::state` is the SheenBidi paragraph
    alone: it keeps a pointer to the text, which a line reads only to find
    mirrors, as the edge never does. Not chosen: a copy of the text in the
    state (nothing reads it, so no test could fail without it).
  - **Unattended decision:** `Worker(WorkerOutput &, UnicodeText &)` keeps the
    port and gives it back as `Text()`, for the `TextLayouter` it builds in
    batch 2. Not chosen: leaving the port to the layouter's entry alone, which
    would put the constructor's change in the entry that also needs the text.
  - `sys/loop`: waits with the timeout to the handler's `NextDeadline()`,
    calls `OnTime()` when it passes, and watches the app connection for
    writing while `WantsAppWritable()`. `LoopHandler` gains those calls.
  - `sys/output`: `Now()` and `ToApp`'s `EAGAIN` as "not taken".
  - `main.cc`: builds `Unicode` before the sandbox. The allow-list gains
    no call: the spike's one `SIGSYS` was glibc's first `malloc` calling
    `getrandom` in a test child that had allocated nothing before the
    filter, so `worker-sandboxed`'s child allocates before it enters, as
    `main` does, and musl's allocator makes no such call.

### Display core: `<C>/core/`

- **Job:** R36, R37, R47 to R50 and the core's rows of R5, R46, Frame times,
  Window record, Decorations, Cursors and Messages.
- **Interface:**
  - `input_events`: `Scroll {source, dx, dy, stop}`; `KeyPress` gains
    `keycode` and `repeats`, `KeyRelease` `keycode`.
  - `key_repeat` (new): `KeyRepeat`: `Press(keycode, repeats, press, now)`,
    `Release(keycode)`, `FocusLost()`, `OnTime(now) ->
    std::optional<KeyPress>` and `Deadline()`, by R36's times.
  - `windows`: `Window` gains its minimum, `resizable`,
    the worker's cursor shape and the size of the buffer it shows. `At` gives `Part::kResize` with a
    `ResizeEdge`, by [Decorations](spec.md#decorations)' precedence.
    `Resize(key, edge, start box, dx, dy) -> PixelRect` applies R47's
    bounds, the app connection's other windows' device pixels among them.
  - `decorations`: the resize bands; the mark (fill and title text), drawn
    while the window's worker's `WorkerState` flag is set; the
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
    size after it, the 2-buffer count taking only the current size's, the
    old-size ones retiring; `cursor` naming an open window); `ResizeState` per window,
    owned by `WorkerState`, keeps only whether a `resize`
    is outstanding, whether one is due with its retry time, and the size
    last sent, the wanted size being
    `WindowStack`'s. A `resize` is outstanding only once the worker's
    connection took it; one it couldn't take (scene-workers R6) leaves the
    window's resize due, retried 16 ms after the refusal with
    `WindowStack`'s size then and not before; the due state clears when
    nothing is due at the retry and when the worker goes, so a past
    deadline never stays. A re-created window whose `window` size differs
    from the shown one gets a `resize` to the shown size. Old-size buffers
    are released once a new-size frame is shown. `not_responding` is a
    per-worker flag of its own, set by `not-responding` and cleared only
    by `responding`; the sync watchdog's unresponsive flag is cleared only
    by `synced`.
  - `frame_stats`: `worker-partial` and `worker-full` from each `frame`'s
    `draw-time`, full when its damage covers more than half its buffer's
    area, which the core knows from the buffer, so the worker doesn't
    classify; `draw-time`'s range bounds the histogram's keys.
  - `window_record`: `not-responding`, below `unresponsive`, read from the
    window's worker's `WorkerState` flag, which `Window` never copies.
  - `startup`: `ReadStartupFile` gives `StartupEntry {AppProgram program;
    std::string title;}`, R5's `app` node included; `StartupQueue` holds
    entries.
  - `process_queue`: `StartsTestClient` becomes `StartsApp` (an entry's
    index).
  - `display_model`: handles the new worker messages and `Scroll`, runs
    `KeyRepeat` from `OnInput` and `OnTime` (its deadline joins
    `NextDeadline`), sends `resize` per `ResizeState`, and prints the
    not-responding lines. `CoreOutput::StartTestClient` becomes
    `StartApp(StartupEntry)`, its `AppProgram` carried explicitly to
    `start-app`, never read from the title, and a failed start prints the
    line of its program. `CoreOutput::Send`, one pure virtual call, reports
    whether the worker's connection took the message.
  - `messages`: the three lines of [Messages](spec.md#messages).

### Display core edges: `<C>/devices/`, `<C>/sys/`

- **Job:** R36's and R37's input, R6's request.
- **Interface:** `devices/input` turns libinput's
  `POINTER_SCROLL_WHEEL` (its v120 values), `_FINGER` (a stop when both
  axes read 0) and `_CONTINUOUS` into `Scroll`, in points, rounding each
  value and clamping it to `i32` there, at the edge. `devices/keymap`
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
    `Length` (`auto` or units), `Offset`, `Duration` (a duration role or
    token, or `std::chrono::milliseconds`), `Easing`, `Property`) and
    `toolkit.h`, which includes them all. Public classes carry
    `SOLIBRE_TOOLKIT_EXPORT`. Main shapes:
    - `Application`: `Connect() -> std::expected<void, Error>`, `Run() ->
      int`, `Quit(int)`, `Post(std::function<void()>)`,
      `After(std::chrono::milliseconds, std::function<void()>)`,
      `CreateWindow(title, Size, Size minimum, bool resizable) ->
      std::expected<std::reference_wrapper<Window>, Error>`.
    - `Widget`, the base of every widget, with the item setters, each
      `std::expected<void, Error>`, taking the typed `Length`, `Offset`
      and `Duration` of `types.h`, never strings. Apps don't subclass
      widgets: no virtual function but the destructor; each concrete
      widget class is `final`, with public constructors apps call; only
      the `Widget` base's constructor, taking the `detail` node state, is
      reachable by the library alone. Roles are set inside the library alone
      (R27), and placement is only the item setters (`x` and `y` under a
      `Box`). `CreateWindow` is the one window factory.
    - A container's `Add`, `Insert` and `SetContent` are templates over
      `std::derived_from<Widget>` that take `std::unique_ptr<W>` and give
      `std::expected<std::reference_wrapper<W>, Error>`, calling one
      non-template call each.
    - `Error` is an `enum class` with one value per rule of
      [Tree rules](spec.md#tree-rules) and [Limits](spec.md#limits) a call
      can break, `kNotConnected` and `kAlreadyConnected` (a second
      `Connect`).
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
    joins the window, kept through sessions, and taken from a free list of
    ids whose removal has been committed, so they stay bounded), each node's full property
    record, children order, dirty set, and its `scene::WindowCounts`.
    The checks test every rule through `scene/rules.h` alone, before a
    record changes, and give the `Error` for the `Rule` broken (R56). They
    run in `NodeState`'s three checked calls, which an app's setters reach
    and which ask the node's window model for what is the window's (its
    counts and the transaction's change count): `Edit(change)` tests a copy
    of the record as a whole and replaces the record, `Adopt(child,
    placement)` and `Release(child)` do the same for the tree (a subtree
    built outside a window is tested whole when it joins one), and
    `AddMotion`. A refused call changes nothing and queues nothing.
    `Flush() -> messages` gives the dirty nodes' `node-add` (with `before`
    for `Insert`), `set-` and
    `node-remove` messages, each as an `Outbound` (the message and, for a
    surface, its sealed pixels); `Replay()` gives the whole window (R54) at its
    latest `resized` size, children in their order, every
    field's `seen` back to 0.
  - `core/rows`: `RowsToChange(held rows, first, last) -> RowsChange` (the
    rows to build and the rows to drop, R42), pure.
  - Session handling is part of `ToolkitCore`: `hello` and `join`, the held
    first transaction, each `ping`'s `pong` sent in its place in the
    turn's order, after the callbacks of the messages read before it
    (R53), `session` n ≠ 0 to every model's `Replay`, split into
    transactions of at most 4,096 changes, each ending in a `commit`
    (R54).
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
    owner of the session, `Dispatch`, `Timers` and `PostQueue`, and the
    registry of the windows' `WindowModel`s by id (each `Window` owns its
    model and registers it). `Turn(Received)`: the received messages in
    order through the session and `Dispatch`, then the posted functions in
    order, then the due timers, then every dirty model's `Flush` and each
    window closed in the turn's `destroy-window`, in one transaction with
    one `commit` when any change, none otherwise (R52), then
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
    rows as each `RowsChange` says, through its row builder, so an app
    supplies only each row's content and keeps no row policy. `TextField`
    leaves R35's `seen` to `Dispatch`.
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
  - Open: the widget classes keep their state as private members of the
    installed headers (`List::rows_`, a container's children), and `api/`
    logic such as `List::SetRowCount` grows on it. Before the soname leaves 0
    that state moves behind `detail::WidgetNode` (rebuild-3
    architecture-reviewer 8, deferred).

### Demo: `<A>/`

- **Job:** R4, R58, R59.
- **Interface:** `core/demo_state`: `DemoState` with `Count()`, `Click()`,
  `Echo(text) -> std::string` and `Digits(text) -> std::string` (R58's
  rules), pure. `demo_window`: `DemoWindow(Application &, Sleep)` builds
  [Demo window](spec.md#demo-window) and wires each part to `DemoState`;
  `Sleep` blocks the event loop for the freeze button, so a test can pass a
  fake. `run_demo`: `RunDemo(Application &, Sleep, Say)` connects (an
  application that is connected runs as it is), makes the `DemoWindow`,
  runs the loop and gives each failure's line of the Messages table to
  `Say`, so a test checks the lines and the status without a display.
  `main.cc`: `RunDemo` with the real sleep and a `Say` that writes to
  standard error, taking no option and never changing its identity (the
  process helper starts it as `app`, R6). `manifest.kdl`: R4's node.

### Vendored libraries: `vendor/libraries/<folder>/`, `src/<kind>/<bundle>/`

- **Job:** R7.
- **Interface:** each library's `get.sh` through `scripts/fetch-release.sh`
  with its SHA-256; `src/<kind>/<bundle>/build.mk` (ABI, options, licence words)
  and `manifest.kdl`. libunibreak builds with `configure --host`, as mtdev
  does; SheenBidi 3.0.0 by compiling its unity source (`Source/SheenBidi.c`,
  `SB_CONFIG_UNITY`) with the toolchain in its own stamp rule, as the spike
  did, with soname `libSheenBidi.so.3`. Each also builds natively, as
  `freetype-native` does, for the tests, and the conformance files come
  from the two archives (spec R69).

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
  before its screendumps (R28). The demo is started only through the
  shipped startup file's `start-app`; the spike's `MEASURE_DEMO` modes and
  `smoke::start_demo` are not kept, R71's rows replacing them, and Q4's
  step fails naming the count when either frame floor isn't met.

### Gates and tests

- **Job:** [Testing](#testing), [Boundary rules](#boundary-rules), Q1, Q2,
  Q6, Q7.
- **Interface:**
  - `scripts/check`: its new rules and `# No guide` lines (the manifests,
    the theme, `toolkit.map`, `src/*/*/tests/unicode/*.txt`); `CXX_FOLDERS` gains
    `<K>`, `<A>`, `src/libraries/org.solibre.toolkit/tests` and `src/applications/org.solibre.demo/tests`,
    and each of those four folders gets a `.clang-format` relative symlink
    to `src/libraries/org.solibre.udev/.clang-format` (gui-toolchain's rule).
    `cxx_lint` gives the display worker's group, its tests included, the
    native libunibreak and SheenBidi include folders beside `text_flags`'
    FreeType and HarfBuzz ones, through `_print-text-includes`, so
    `<W>/sys/unicode.cc` and the `worker-text` tests stay in the native
    checks.
  - `.clang-tidy`'s `HeaderFilterRegex` gains `toolkit` and `demo`.
  - `scripts/audit`: two new fuzz harnesses,
    `src/services/org.solibre.display/tests/fuzz/fuzz_text_layout.cc` and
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
  every spec folder (config-service R78);
  `<K>/docs/Doxyfile` over `<K>/include/solibre/toolkit/`, excluding
  `solibre::toolkit::detail`, with config-service's settings.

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
- **Toolkit:** public types (`Size`, `Length`, `Offset`, `Duration`,
  `Error`) in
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
  `region` `pressed` → `AppOutbox`; at the event's end `Worker` →
  `PingWatch::AfterEvent` → `ping` → `AppOutbox` → `Taken` once the
  connection takes it. Release → `released`, `clicked`, then a ping (at
  once, or when the pong of the first comes) → `ToolkitCore::Turn` →
  `Dispatch` → the button's `NodeEvents::Region` → its `OnClicked` → the
  `pong` after it → the turn's transaction. A callback that blocks, as the
  freeze button's does, holds that `pong` back, so R48 marks it.
- **Typing** (R26, R28 to R36): `key` (repeats from `KeyRepeat`) →
  `Interaction`'s edit effect → `WindowScene` applies it through the
  field's `FieldEditor`, over a layout of the field's current text that it
  lays out then (`LayFieldText`, which `frame.cc` also lays the field's own
  text with), not over the last frame's, which R46's pacing may leave
  behind the text; `OnKey` and `OnPointer` take the `Styling` for it → `ApplyEdit` (serial) → the next frame → `edited`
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
  the connection didn't take is retried 16 ms after the refusal) → the
  worker's `WindowScene::Resize` lays out again; `MakeBuffer` at the new
  size → `resized`, `buffer`s, `frame` → the core shows it and releases the
  old buffers; the worker drops them and sends the app `resized`.
- **Not responding** (R48, R49): a ping, sent or kept by `AppOutbox`,
  unanswered for 5 seconds from when it was sent or kept →
  `not-responding` → the core marks the windows, the record and the line;
  everything in the worker goes on. The pong → `responding`. The app's end
  → `PingWatch::AppGone`.
- **A new worker** (R54): scene-workers' crash flow, the worker's
  `ResizeState`s reset with it; `session n` → the toolkit's `Replay` in
  transactions of at most 4,096 changes, each ending in a `commit`, each window at its latest `resized` size and every
  `seen` 0 → a window whose `window` size differs from `WindowStack`'s →
  `resize` to `WindowStack`'s size.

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
  nothing changed; `Run`'s status (R57), and `Application::LastFailure()`,
  the cause of a failed connection as a line (`Received::failure`,
  `Transport::Failure()`, kept by `ToolkitCore`). It never prints or exits.
- **Demo:** `RunDemo` gives 1 and its line when `Connect` fails (`demo: cannot
  connect to the display`) or the window cannot be made (`demo: cannot make
  the window`), else `Run`'s status, with `demo: <cause>` when that status is
  not 0 and `LastFailure()` is not empty. `main` writes the lines to standard
  error and exits with the status.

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
    is taken; the freeze button's press and release, a callback blocking
    after the last pong, is marked), `window_buffers` (a window gone while
    its old buffer is held) and `worker` (a theme change rebuilds the
    `TextLayouter` and lays every window out again; a removed list ends its
    drag and its eased scroll's deadline; 4,097 `animate` before a commit
    are a protocol error). A worst-case scene (a list of 1,000 text rows,
    a depth-16 nest of auto-sized rows, a 1,024-byte unbroken word, each
    through a resize) asserts that layout's content-size calls and
    `ShapeRun` calls grow linearly, counted through the fakes, not timed;
    lists nested 32 deep, scrolled to their highest rows, resolve with no
    overflow under UBSan.
  - `scene-rules` (new kind): each predicate of `rules.h` and
    `WindowCounts` at and past each bound, shared by both callers.
  - `worker-text`: R69's four conformance files, committed under
    `src/services/org.solibre.display/tests/unicode/` at the versions R69 names, through
    `UnicodeText` (and `Lay` once it exists), the skipped cases named in the
    test with libunibreak's reasons and checked against the `test_skips.h` of
    the vendored archive; fallback, ellipsis and emoji advances with the
    shipped fonts.
  - `worker-render`, `demo-render`: [Reference cases](spec.md#reference-cases);
    `demo scale 2` writes `demo-boxes.txt` and checks the list's height.
  - `worker-sys`, `worker-sandboxed`: the loop's timeout and writable
    watch; the sandboxed session also resizes (new memfds), lays out text
    with fallback faces and reads the clock, with no `SIGSYS`.
  - `display-core`: `key_repeat`, `windows` (R47's bounds), `router`
    (resize grab, scroll, cursor), `cursors`, `decorations`, `workers` (each
    new Limits row, a `cursor` to a window not open among them; a `resize`
    the connection didn't take retried 16 ms after with the newest size,
    and no deadline left once nothing is due or the worker is gone;
    `synced` never clearing not responding, nor `responding` unresponsive),
    `frame_stats`, `window_record`, `startup` (R5) and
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
  - `tools/protogen/tests/`: struct fields; `display-protocol`: version 2's
    codecs.
  - bats: `edition_image.bats` (R61, R4's manifest parsed with
    `tools.kdlnodes`, `NEEDED` and `RUNPATH`), `make_noop_build.bats` and
    `component_rebuilds.bats` (R62), `check_docs.bats`, `check_lines.bats`
    for the new rules, `smoke_test.bats`.
- **Audit:** the decoders' harnesses over version 2 seeds, the two new
  harnesses (Q2; the property-value harness asserts every parsed number is
  finite and in range), Mull and gcovr over the new code (Q1), the edge lint and
  the smoke test (Q3 to Q5).
- **Left out of the floor (Q1):** `<A>/main.cc`, `<K>/sys/` calls that only
  QEMU reaches, and as before.
- **Line estimates (Q6):** the process helper was 1,992 of 2,000 in the
  spike, 8 lines of room before its tests were migrated; if the rebuild
  passes 2,000 it saves lines in `ProcessTable`'s one table of programs and
  `main.cc`'s one open loop, never by raising the limit. The device helper
  none (no line enters `<D>/shared/` or
  `<D>/helper-common/`, which both count).
- **To prove in the spike** (risks first; the spike's results in brackets):
  1. **Q4's frame budget** under QEMU at scale 2: the demo's full frame
     (text with fallback, the list) under 150 ms at p95, and the progress
     bar's and caret's partial frames under 33 ms. [Held without `Resolve`:
     full p95 53.2 ms, partial 3.6 ms; the rebuild measures it again with
     `Resolve` in the loop as soon as the demo draws.]
  2. **The two libraries:** each builds with the toolchain as a shared
     library, with the sonames the spec gives (`libunibreak.so.6`,
     `libSheenBidi.so.3`) and only musl `NEEDED`; the worker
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
| R8 | Schemas and generator, Scene worker core, Display core, Process helper, Toolkit (`toolkit_core`) |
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
| R48 | Scene worker core (`ping`, `app_outbox`, `worker`), Display core (`workers`, `decorations`, `window_record`, `display_model`, `messages`), Toolkit (`toolkit_core`), Smoke test |
| R49 | Scene worker core (`window_scene`, `worker`) |
| R50 | Display core (`cursors`, `session`, `router`), Scene worker core (`interaction`) |
| R51 | Toolkit (`include`, `api`, `window_model`) |
| R52 | Toolkit (`window_model`, `toolkit_core`) |
| R53 | Toolkit (`toolkit_core`) |
| R54 | Toolkit (`window_model` `Replay`, `toolkit_core`, `ports` `PixelSealer`), Display core (`workers`) |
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
  `scene/…` and `protocol/app.h`; `api/` names only its own files,
  `include/` and `core/`, never `scene/` or `protocol/`, so every refusal
  goes through `WindowModel`'s `Check…` calls; `sys/` adds to `core/`'s
  list `core/`, the three shared headers and `<solibre/paths.h>`;
  `core/` never names `api/` or `sys/`, and `sys/` never `api/`, with no
  exception: `api/` reaches `sys/` only through `core/platform.h`'s
  `ConnectPlatform`, which `sys/` defines. `cxx-system-include` allows
  system headers in `<K>/sys/` alone. This rule, `scene-include` and
  `program-protocol` are written before the code they cover.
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
| 2026-11-22 | Approach, Scene worker core | Kept: `WindowScene`, `Resolve`/`Diff`, `AppOutbox`, `PingWatch` and `ReadyAt`. The spike's `ViewState` beside the tree (per-window state in `Worker`'s maps, damage worked out at each source, hit tests on committed boxes, integral boxes) was tried and rejected | spike-1 architecture-reviewer 1 to 5, spec-reviewer 15, project-docs-reviewer 2 |
| 2026-11-22 | Vendored libraries, Testing | SheenBidi 3.0.0 from its unity source, `libSheenBidi.so.3`; the conformance files and skips of spec R69 | spike run 1; spike-1 spec-reviewer 10, 21 and 22 |
| 2026-11-22 | Scene worker core (`unicode`), Scene worker edges (`unicode`, `main.cc`) | `Bidi` takes a base direction and `Reorder` goes through the library's line (L1, L2); line breaks pass `-strict`; no warm-up, the `SIGSYS` having been glibc's `getrandom` in a test child | spike runs 1 and 2; spike-1 spec-reviewer 17, resource-leak-reviewer 6 |
| 2026-11-22 | Schemas and generator | The inline struct syntax, the `text-wrap` enum name, `default=` on struct fields, `set-field` with the whole `container`, `node-add`'s `before` | spike run 2; spike-1 spec-reviewer 9, architecture-reviewer 13, bug-reviewer 10 |
| 2026-11-22 | Approach, Scene worker core (`ping`, `worker`), Toolkit (`toolkit_core`), Flows | `PingWatch::AfterEvent` makes a ping due at each event's end, the pong of the outstanding one releasing it; the toolkit answers a ping after the callbacks before it; `AppGone` ends the watch | spike-1 architecture-reviewer 6, spec-reviewer 7, bug-reviewer 1 and 25 |
| 2026-11-22 | Scene rules, Scene worker core (`scene_tree`) | One `ParseDecimal`; `Apply` parses every value once and takes the motion messages as counted changes; every version 2 rule is a predicate first | spike-1 security-reviewer 2, 4 and 5, resource-leak-reviewer 2, architecture-reviewer 7, bug-reviewer 7 |
| 2026-11-22 | Scene worker core (`layout`, `text_layout`, `frame`, `scene_draw`), Testing | Layout memoised per pass and in `double` to `Resolve`; text shaped once per run with prefix sums and a bounded struct-keyed cache; a flat reused `ResolvedFrame` with one saturating conversion; drawing only what meets the damage; a worst-case scene test by counts | spike-1 performance-reviewer 1 to 8, security-reviewer 1, bug-reviewer 23 |
| 2026-11-22 | Scene worker core (`window_scene`, `interaction`, `field_editor`, `window_buffers`, `worker_output`, `worker`) | Per-node state goes with its node; the grab before the band; per-window, per-keycode key presses and taken keycodes; caret rules; retiring buffers with their window; a pure virtual `Now()`; no other per-window map in `Worker` | spike-1 bug-reviewer 6, 12, 13, 14, 16, 20 and 21, resource-leak-reviewer 3 to 5, architecture-reviewer 2 and 10, security-reviewer 11 |
| 2026-11-22 | Display core, Display core edges | `WorkerState` owns `ResizeState` and checks `resized` and `cursor`; the cursor shape on `Window`; a due resize that clears; two flags for the two marks; the core classifies frames by buffer area; scroll values rounded and clamped at the edge; `AppProgram` carried explicitly; one pure virtual `Send` | spike-1 architecture-reviewer 9 and 10, bug-reviewer 4, 5, 11 and 28, security-reviewer 3, 6, 7, 8 and 9, spec-reviewer 8 |
| 2026-11-22 | Toolkit, Demo, Boundary rules | `kAlreadyConnected`; widgets not subclassed, typed values, one window factory; session folded into `ToolkitCore`, `dispatch` kept; ids from a free list; `before` and ordered replay; destroys in the turn's transaction; `api/` names no `scene/`; the demo takes no option | spike-1 resource-leak-reviewer 1, architecture-reviewer 7, 8, 12 and 15, bug-reviewer 3, 10, 22 and 26, spec-reviewer 16, security-reviewer 10, project-docs-reviewer 8 |
| 2026-11-22 | Decisions, Smoke test, Testing | The demo's two button rows and the list's height; the smoke rows replace the spike's `MEASURE_DEMO` modes; the process helper at 1,992 lines and where to save | spike-1 spec-reviewer 11 and 16, project-docs-reviewer 6 |
| 2026-11-22 | Scene worker core (`worker`) | `AfterEvent` is told of any app message the event gave `AppOutbox`, sent, kept or dropped, as spec R48 counts | reapprove-1 spec-reviewer 3 |
| 2026-11-22 | Toolkit, Boundary types | Concrete widgets are `final` with public constructors, only the `Widget` base's library-only; `types.h` and the public types gain `Duration` | reapprove-1 architecture-reviewer 1 and 2 |
| 2026-11-22 | Display core (`windows`, `decorations`, `window_record`) | `Window` has no `not_responding`; the mark and the record read the worker's `WorkerState` flag | reapprove-1 architecture-reviewer 3: one fact, one owner |
| 2026-11-22 | Schemas and generator | `default=` is limited to integers, bools and enum labels; the generator checks each against its field | build batch 1 (entry 1.2) |
| 2026-11-22 | Scene rules | `ParseColourValue` never fails; `ParseAnimated` takes an `AnimatedKind`; the rules take `Kind`, `ItemBounds` and numbers instead of the generated types; the values and rules are `scene-rules` tests and a fuzz harness | build batch 1 (entries 1.3 and 1.4) |
| 2026-11-22 | Schemas and generator, Scene rules, Scene worker core (`scene_tree`, `layout`, `scene_draw`, `regions`), Test client | `max-width` and `max-height` start at -1; an empty offset or spacing is 0; `CheckRole`; the tree keeps parsed properties and reports four change flags; the first `layout` places `none` only; the test client speaks version 2 | build batch 1 (entries 1.5 to 1.7) |
| 2026-11-22 | Scene worker core (`worker`, `worker_output`), Display core (`frame_stats`, `display_model`) | `Now()` in microseconds stamps `draw-time`; `RecordWorker` counts a worker's frames, full above half the buffer's area | build batch 1 (entry 1.8) |
| 2026-11-23 | Scene worker edges (`unicode`), Scene worker core (`worker`), Testing | A text or line the edge could not analyse gives a neutral result; `BidiParagraph::state` is the SheenBidi paragraph alone; `Worker` takes and keeps the `UnicodeText &`; the `worker-text` skips are checked against the vendored `test_skips.h` | rebuild 1.10; the spike's `Scripts` did not check `SBScriptLocatorCreate` (spike-1 resource-leak-reviewer 6). Unattended decisions. |
| 2026-11-23 | Drawing, text and render, Scene worker core (`tokens`) | `TextShaper` gains `FallbackCount()`, pure virtual with `ShapeRun`, `Covers` and `Metrics`; `Fonts` makes one face for each (file, size, weight), so two tokens of one size and weight share their masks; `FontError`'s token is `fallback <n>` for a file only a fallback names; `DrawImage`'s `alpha` is honoured by the CPU renderer; `ResolveSpacing` and `ResolveDuration` take the tree's parsed `scene::Quantity`; `ControlStates` is in `tokens.h` | build batch 2 (entries 2.1 to 2.3). Unattended decision: `FallbackCount()`. Not chosen: asking `Covers` of fallbacks 0 to 6 until one answers, which cannot tell a missing fallback from an uncovered code point. |
| 2026-11-23 | Scene worker core (`text_layout`) | Everything in device pixels, `Scale()` for the conversion; the lines tile the text (a line's `begin` and `end`, its hanging spaces and its paragraph's end in it); trailing spaces and tabs hang from a soft-wrapped line and count on a paragraph's last; a caret stop is the trailing edge of the grapheme before it, or at a line's start the leading edge of the grapheme that starts it; `HitTest` reads the first line's stops; a break opportunity inside a grapheme is not taken; a code point that needs no glyph (joiners, selectors, bidi marks, controls) does not count against a face; with wrap none each line wider than its box ends with the ellipsis, as the last shown line of a cut text does | build batch 2 (entry 2.4). Unattended decisions. Not chosen: the layouter in logical units (it would convert every advance twice); trailing spaces counting in every line's width (a wrapped line would look indented under `end` and `centre`); a caret at both edges of a bidirectional junction. |
| 2026-11-23 | Testing | The conformance files run through `Lay` with the real edge and a shaper of one 10-pixel glyph for each code point: line starts against the file's break opportunities filled greedily, the caret stops against the grapheme boundaries, and the glyphs' order against the 45,832 cases of `BidiCharacterTest.txt` whose first strong character gives the file's base direction (the other 45,875 fix the other direction, and the edge's own test runs them all); `fuzz_text_layout` runs the real edge with a shaper of its own over any valid UTF-8 of at most 4,096 bytes | build batch 2 (entry 2.5). Unattended decision. Not chosen: asking `Lay` for a fixed direction, which no requirement asks for. |
| 2026-11-23 | Scene worker core (`layout`, `frame`, `scene_draw`, `window_scene`, `worker`, `regions`) | Unattended decision: `LayOut` also takes the `Theme`, since padding, gap and font tokens need it (not chosen: the layouter holding the theme, which text has no use for). A box is from the top-left of its frame (the nearest scroll or list, else the content box), so a scroll's content moving changes no box; `Resolve` adds each frame's base and the offsets as it walks the tree in order. `Resolve(inputs, frame)` fills the frame it is given, so the two frames `WindowScene` holds swap and reuse their storage (not chosen: returning a new frame, which allocates each time). The part of a node that is shown (`visible`, its box cut to the clips) is what `Diff` damages and what hit tests read; a node with none is not drawn and its text is not laid out. `Frame(now, Styling)` gives the damage and `Draw(list, region)` draws the last frame within a region, because each of a window's two buffers owns damage of its own that its frame must cover (not chosen: `Frame` returning the draw list, which fits one buffer). A frame's `draw-time` counts its resolve and its draw (not chosen: the draw alone, which leaves the layout out). `ChangeDamage` and `DrawWindow` are gone; the worker's damage is `Diff` alone, which replaces the earlier decision's changed-node boxes. `regions` stays until `Interaction` replaces it. | build batch 2, entries 2.6 to 2.8 |
| 2026-11-23 | Scene worker core (`motion`, `interaction`, `window_scene`, `window_buffers`, `worker`, `scene_tree`, `frame`), Scene worker edges (`loop`, `driver`), Testing | Unattended decision: `Animator::Shown` has one overload for each kind of value (colour, number, offsets against a `basis`), `OnCommit` takes the latest `Layout` and a `MotionStyle` (theme and variant), `OnCreate` starts the animations of a window shown for the first time, and `Ended` gives the animations to drop with `EndAnimation`; state colours are `ShownColour(node, slot, target, now, ms)`, not read by `Resolve` until entry 5.1 (not chosen: transitions keyed by committed strings, which cannot mix units). `scene_tree` now reports an animation added with its node as `started` (it did not, so a node and its `animate` in one transaction never ran). `WindowBuffers::Paced` and `ReadyAt` hold a moving window's frames 16 ms apart, measured from the last frame made, not sent, so an animation that changes no pixel cannot spin the loop; `Worker::NextDeadline` is the earliest `ReadyAt` of a moving window with a free buffer, and none otherwise. The loop's handler gives `WaitMs()` (-1 for none) and `OnTimeout()`. `Interaction` takes the `ResolvedFrame` (which gains the scale and a node's `enabled`) and `WindowScene` the window id; hover is kept for 5.1. `regions` and its test are gone. The four reference cases live in a new `worker-text` program, `test_worker_references`, since `text scripts` needs the real Unicode edge, and their files are `text-wrap` and `text-scripts` (a space breaks the Makefile's patterns). C7 and C8 are one commit, since the working tree could not be split between them with the gate refusing unstaged changes (not chosen: two gate runs of an hour each). | build batch 2, entries 2.9 to 2.11 |
| 2026-11-23 | Toolkit (`window_model`, `node_state`, `ports`, `events`, `rows`, `dispatch`), Testing | Unattended decisions for the model: the checks are `NodeState`'s `Edit` (the whole new record tested, then replaced), `Adopt`, `Release` and `AddMotion`, reaching the window model for the window's counts, so a widget outside a window is checked by the rules that need no window and a subtree joins a window whole (not chosen: a `Check…` for each setter, which would repeat each rule at each call). `Error` gains `kOutOfRange` for a title of 0 or more than 128 bytes and for the typed values; a window side above 4,096 is `kWindowTooWide`, and the device-pixel limits are not tested, since the scale is the worker's. The 4,096-change limit counts the messages the next transaction will hold across every window, through one `PendingChanges` the loop resets once it has sent them (a node's add and set, a motion, a remove). A field's text is at most 1,024 bytes (`kFieldTextTooLong`) and its placeholder and any label 256 (`kTextTooLong`). Ids are taken lowest first, and the ids of a removed subtree are free once the flush that sent its `node-remove` is made. A flush walks the tree, parents before children, each new node's `before` the first sibling after it the worker already knows. `Accept` keeps an edit's text and serial without sending it; an `Amend` that breaks a rule is dropped and the edit stands. `RowsToChange` takes the held rows as a set, wants nothing for `first` after `last`, and never reaches past row 999,999; `Dispatch` also clamps to the list's rows. `Message` carries `SetSurfaceOut` and each flushed message is an `Outbound` with its sealed pixels, so `Send(message, pixels)` is the one call that moves a descriptor. A replay of a window of more than about 2,000 nodes would hold more than 4,096 messages in one transaction, which R54 asks for and the limit refuses; it is not split. The toolkit's Doxygen pages need the namespace documented, or they do not warn of undocumented members. | build batch 3, entries 3.1 and 3.2 (C9) |
| 2026-11-23 | Toolkit (`toolkit_core`, `timers`, `post_queue`, `platform`, `sys/`), Boundary rules | Unattended decisions for the loop and its edge: `ToolkitCore` hands out window ids (`NextWindowId`, from 1, never reused) and owns the `PendingChanges` the models share, which it resets once a transaction is sent (a `session`'s replay counts as one). A `pong` is sent where its `ping` is read, ahead of the turn's transaction. A window being closed when a `session` arrives is left out of the replay and made one the worker never heard of (`WindowModel::Forget`), so its `destroy-window` is not sent to a worker that has no such window; `Turn` takes its `Received` by reference. `hello` and `join` answer every `session`, and the replay's `commit` is sent only when a window was replayed. `sys/` has a file for each port (`SocketTransport`, `SocketPlatform`, `EventFdWaker`, `MemfdSealer`, `SteadyClock`) and `Report`, one line on standard error for a failure the toolkit cannot hand back, and `ConnectPlatformAt(path)` beside `ConnectPlatform()` so a test connects to a socket in its scratch folder (not chosen: `ConnectPlatform` alone, whose success only QEMU reaches). `MemfdSealer` refuses a side of 0 or over 2,048 and a pixel count that is not width times height with `kOutOfRange`, as it does a kernel with no memory. `sys/` may include the service kit's `kit/unique_fd.h`, which the shared transport's own types are made of. A quoted include in the toolkit's layers is a sibling's plain name or `core/<file>.h` (from `api/` and `sys/`), and the public headers are angle includes: the escape rule's own wording. | build batch 3, entries 3.3 and 3.4 (C10) |
| 2026-11-23 | Toolkit (`api/`, `include/`, `core/` values, edits, looks, widget node, `node_state`, `window_model`), Testing | Unattended decisions for the public widgets: `Container`, a base with a protected constructor, holds `Add`, `Insert`, `Remove` (a template over the child's type, giving it back) and `Clear` and the box setters, and `Column`, `Row` and `Box` are its three `final` classes (not chosen: each repeating them, or `Box` as the base, since `Box` is direction `none`). `Widget` has no virtual function but its destructor: each widget owns a library-only `WidgetNode` (in `core/`, as `NodeEvents::Region` names the interface's `RegionKind`) that holds its `NodeState` and the handlers it set (not chosen: widgets implementing `NodeEvents`). `api/` includes no protocol or scene header, so each setter is one call to a function of `core/edits` that checks the typed value (`core/values`: its range, its text as the interface takes it, the enumerations' mapping, a label cut at a code point within 256 bytes) and changes the record through `Edit`, and each default look is a `core/looks` function. The public types gain `Metric` (a spacing or radius), `Keyframe` and `Animation` (`Animate`'s values, typed by the property's kind), `Justify`, `Align`, `AlignSelf`, `TextAlign`, `Wrap` and `Overflow` (not chosen: strings for any of them). A window's root is a column with `align` `stretch`, and `SetContent` gives the content `grow` 1, so it fills the window, which an app may undo (not chosen: content sized by the app alone, which would leave each app to fill its window). A widget with a text takes it as its accessibility label until `SetLabel` is called (`Properties::custom_label`); a button holds its text as a label of its own, restyled; a field's label is its placeholder. A record built outside a window is tested whole when its subtree joins one (`CheckRecord`), as the design says it is, so a label made with too long a text is refused when it is added, not made unfit by its constructor. A widget that owns children (a container, a button, a list, a scroll view, a progress bar) leaves its parent first when destroyed, so the worker is sent one `node-remove` for it, not one for each child. `SetContent` of a scroll view or window replaces the content, and keeps the old one when the new cannot join; `List::SetRowCount` at or below a built row drops the rows held at or past the count (see the 2026-11-27 row), a row builder's widget that cannot join builds no row, and `Insert` before a widget that is not a child, and any `Add` that fails, destroy the child they were given. `Image` is made with the `Application` whose sealer it uses (a friend), and `api/testing.h`'s `detail::Connector` connects an application over a platform of a test's own through the private `Attach`, which `Connect` also uses. `ProgressBar` has the spec's boxes and animation and no radius or clip. `toolkit-api` is the test kind over the sources of `core`, `sys` and `api`. The 4,096 changes a transaction holds still refuse a window of over about 2,000 widgets built in one turn, as the earlier row says | build batch 3, entries 3.5 and 3.6 (C11) |
| 2026-11-23 | Toolkit (`toolkit.map`, `manifest.kdl`), Demo, Build, Gates and tests | Unattended decisions for the library and the demo: the library's variables are in the Makefile, with no `build.mk` (nothing else reads them), its sources are `core/`, `api/` and `sys/`, `<D>/scene/`, the shared `runtime_layout`, `sealed` and `transport` and the `app` codec, linked `-shared` with `-fPIC -fvisibility=hidden`, the version script and libc++'s runpath, and its digest is the library's hash with its public headers', which the demo's link waits for. `toolkit.map` exports `solibre::toolkit::*` with `detail::*` local after it, which GNU ld's first-match rule defeats, so no `detail` type is exported because the library is built hidden and `Application::Impl` carries the hidden attribute; `edition_image.bats` checks `nm -D`. `DemoWindow::Make(Application &, Sleep)` is a factory returning `std::expected`, since the toolkit's calls can fail and a constructor cannot say so (not chosen: a constructor that builds and keeps an error); `Sleep` takes the `std::chrono::seconds` it is to block for. The demo's count label sits in the buttons row centred across the row, which the spec leaves open. Closing the window exits 0 through the toolkit's default (no `OnClose`), as R57 says. The demo's manifest is the one manifest with a node, so `manifests.bats` reads it as `app id name entry` and every other as one comment. The demo's program is staged at `applications/demo.app/demo` from `DEMO_FILES`, and the toolkit as a library bundle. Test kinds `demo-core` (the demo's `core/`) and `demo-render` (`demo_window.cc` over the toolkit's sources and a fake platform), the gate's lint taking the demo as its own group, and the build test's stand-ins gaining `stand_in_toolkit` and `stand_in_demo` | build batch 3, entries 3.7 to 3.9 (C12) |
| 2026-11-24 | Toolkit (`dispatch`) | `Dispatch::On(Edited)` finds the field again by its ids after its handler returns, and amends only a field still there: a handler that removes its field or its window left `Amend` on a freed node. Found by build batch 3; a test under ASan shows it | build batch 3 note, fixed in batch 4 (C13) |
| 2026-11-24 | Scene worker core (`app_outbox`, `ping`, `worker`, `worker_output`), Scene worker edges (`loop`, `driver`, `output`), Display core (`workers`, `decorations`, `window_record`, `display_model`, `messages`), Schemas | Unattended decisions for the outbox, the ping and the mark: (1) `AppOutbox::Send` never sends a message ahead of one kept, so while anything is kept a new `edited`, `rows-wanted` or `resized` replaces the kept one of its field, list or window (moving to the back) and any other message is dropped; `SendPing` and `OnWritable` return the serial of a ping the connection took, and the handshake's `hello` and `session` go straight to `WorkerOutput::ToApp`, as no event of R48's (not chosen: counting them, which would ping an app that has not joined). (2) `PingWatch` counts a ping outstanding from when it is given, and a `pong` is the app's mistake until `Taken` (not chosen: ending the 5 seconds at `Taken`, which the spec says runs from sent or kept). (3) `Worker::EndEvent` runs at the end of each event of the core, the app and the clock, reading `AppOutbox::TakeGave`; the loop watches the app for writing while `WantsAppWritable` and `OnAppWritable` sends what is kept. (4) A new core channel is told `not-responding` again once its handshake is done; a `responding` of an app not marked, and a second `not-responding`, are ignored by the core and print nothing (not chosen: protocol errors, which the spec doesn't ask for). (5) `not-responding` and `responding` are ids 18 and 19 of the worker interface, 17 being left to `scroll`. (6) With both marks, `unresponsive` wins as the spec says, in the fill, the overlay, the title (the app's own) and the record; the worker's flag reaches the drawing and the record through `WindowPredicate`, which `Session::BuildFrame` and `WindowRecord::Text` take (not chosen: a copy on `Window`, against reapprove-1 architecture-reviewer 3). None adds a dependency, a kernel feature or half a day | build batch 4, entries 4.1 to 4.3 (C13) |
| 2026-11-25 | Scene worker core (`rows`, `window_scene`, `frame`, `scene_draw`, `worker`), Gates and tests (`demo-render`, `update-references`) | Unattended decisions for wanted rows and the demo over the worker: (1) `RowsTracker::OnCommit(rows, held)` compares each commit with the one before it (the row count and the rows held), so the tracker needs no word from `ChangedWindow` about a removed row, which is no longer in the tree; it is rebuilt from the tree at each commit and a list that is gone takes its tracker (not chosen: the tracker told of each removal by node id). (2) The range is measured from the rows shown, so it reaches one list height above the first shown row's top and one below the last shown row's bottom, a little more than from the offset; with no `Scroller` yet (6.2) the offset is 0. (3) A row not held is drawn from `ResolvedNode::placeholders`, the shown rows' boxes in device pixels cut to the list's clip, in `placeholder`, so the damage of a built row is its list's box (not chosen: a placeholder node in the tree). (4) `demo-render` links the whole worker (its core, its Unicode edge, the drawing and text layers over the native libraries, the worker codec), with the toolkit's folder before the worker's in the include path as both have a `core/`; its loopback hands each toolkit send to the `Worker` and a mirror of the scene trees, which gives the boxes `demo-boxes.txt` holds, and `_update-references` runs `test_demo_worker`. (5) That kind's sources made the prune goal's lines for its programs pass 4,000 characters, which `make_test_cache.bats` bounds, so the goal now keeps each folder's objects with a line for the folder, and one for the other folders, in place of one exclusion for each object (not chosen: a higher bound, which loosens a test) | build batch 4, entries 4.4 and 4.5 (C14) |
| 2026-11-25 | Process helper, Display core (`startup`, `process_queue`, `messages`, `display_model`), Schemas, Smoke test, Gates and tests | Unattended decisions for starting the demo: (1) `processes` is version 2 with `start-app`'s fields `title` (0 to 64 bytes) then `program` (the enum `app-program`: `test-client` 0, `demo` 1), and the helper, not the codec, refuses an empty title with `test-client` or a non-empty one with `demo` (`EINVAL`), so the codec stays the same shape for both programs (not chosen: a second message for the demo). (2) `ProcessTable` keeps its three descriptors in one array indexed by `Program`, and the names the programs start under in one table beside it; an empty descriptor gives `ENOENT` for any program (the demo's alone is ever empty), and `main.cc` opens the three through one loop over `{name, path, required}`; the process helper's count went from 1,969 to 1,995 of 2,000, nothing from `shared/` or `helper-common/`. (3) `StartupEntry {AppProgram, title}` is the core's own name for the protocol's `AppProgram`; `StartupQueue::Next` gives a `Due {index, entry}`, and `CoreOutput::StartApp(index, entry)` is given the index the purpose `StartsApp` carries (not chosen: an index inside the entry). (4) The demo's entry has an empty title; its failed start prints `cannot start the demo: <strerror>`, and a failed `test-client` the line it printed before. (5) `frame time at scale 2` takes the demo's `count` box from `demo-boxes.txt` through `smoke::demo_box`, which adds the demo window's place in the record, and does not click the window on top afterwards; `step_frame_time` takes the box's name, and prints the worker's two lines, count, p50 and p95, with no floor (7.5). (6) `component_rebuilds.bats` takes libunibreak and SheenBidi out of the chain of stamps that take the newest one's time, as they are built on no other library and the worker's objects follow their digests, and lists the toolkit and the demo among what a shared source or a schema remakes; both were wrong since batch 3, which no gate runs | build batch 4, entries 4.6 to 4.8 (C15) |
| 2026-11-26 | Scene worker core (`interaction`, `focus`, `frame`, `scene_draw`, `window_scene`, `worker`) | Unattended decisions for states, focus and keys: (1) `focus` works over the `ResolvedFrame` (its nodes are in tree order and carry `kind` and `enabled`), as `Interaction` reads only that frame; `WindowScene` prunes at each commit with `Interaction::Retain`, which asks the tree through a function giving each node's `NodeState` (not chosen: `focus` over the `Tree`, which `Interaction` may not take). (2) The worker's `key` carries no keycode (R36's `repeat` is its only addition), so a key's press of a button, and the keys taken, are told apart by keysym (not chosen: adding `keycode` to `key`, which R36's interface table does not list). (3) `Interaction::States(node)` gives pressed, hover and focus; `disabled` is the tree's, added by `ResolveFrame`, so a disabled control is disabled in the frame at once. `FrameInputs` gains `states` (a function from node to `ControlStates`) and its `motion` is no longer const, since the state colours' tracks live in the `Animator` (not chosen: `Resolve` reading `Interaction`, which would make `frame` import `interaction`). A list's nodes resolve by its states but keep no track, as a list's rows are many. (4) A hover redraws; a press, release or the pointer leaving a pressed node redraws only for a button or field, as a region has no look. (5) Enter on a field is `Effects::submitted` and `WindowScene::TakeSubmitted`, since `submitted` is not a `region`; `Effects::taken` says a key is the worker's. (6) The ring is `ResolvedNode::ring` (the outer box cut to the clip, its damage), `ring_colour` and `ring_radius`; `DrawFrame` draws it after its node, also when only it meets the damage. (7) A window's first field takes the focus when keyboard focus is first gained, or at the first frame when that came first (`Interaction::OnFrame`). (8) Tab repeats move the focus again; a held Space or Enter presses the button once. | build batch 5, entries 5.1 to 5.3 |
| 2026-11-26 | Scene worker core (`field_editor`, `interaction`, `frame`, `scene_draw`, `window_scene`, `worker`) | Unattended decisions for the field editor: (1) `FieldEditor` reads a `FieldView` (the text, its `TextLayout` and the scale) in each call, takes its grapheme boundaries from the layout's caret stops and its words from the layout's segments, and `Settle` puts caret and anchor back on a boundary of the text it is then given (a boundary of the new text cannot be known before it is laid out, so a typed grapheme that joins the one after it is settled at the next call); a delete or insert whose bytes are not code-point starts of the text changes nothing (not chosen: holding `UnicodeText`, which `WindowScene` does not have). (2) Home and End with a selection and no Shift collapse it to its start and its end, as the Field keys table's lead says of every move (not chosen: Home and End always going to the text's ends). (3) `Interaction` gives `Effects::edits` (`FieldEdit`: a key, typed text, a press, a drag; pointer places in device pixels, which `WindowScene` turns into layout places with the field's `text_origin`, scroll included); printable text is the display-core rule, Control with a letter is never text, and Ctrl+A is the keysym `a` or `A` with Control. (4) A field's editor is made when the field is first edited or focused, with the caret at the end of its text, and goes with its node at a commit. `WindowScene::OnPointer` takes the time, for R32's double press. (5) An edit's new text is `WindowScene::TakeChanges`, which entry 5.7 writes into the trees and sends as `edited`; until then `Worker` drops it. (6) `ResolveFrame` takes `FieldsOf`, which gives each field's scroll, caret and selection; a field with an editor keeps the layout of its text even when its colour is transparent, and `DrawText` draws none then; `ResolvedNode` gains `caret` and `selection` with their colours; the caret is drawn only for the focused field of a window with keyboard focus, kept inside the box when at its right edge (the blink is 5.6), and a selection is drawn whether or not the window has focus, as one box for each run of graphemes. (7) After a double press, a drag keeps the segment's start as the anchor. | build batch 5, entries 5.4 and 5.5 |
| 2026-11-26 | Scene worker core (`field_editor`, `window_scene`, `worker`), Gates and tests (`demo-render`) | Unattended decisions for the blink and edits end to end: (1) the blink's phase runs from the field taking the focus only, as R28 says, so a key does not restart it; a key or pointer event only moves the 10 seconds after which the caret stays shown (not chosen: showing the caret and restarting the phase at each key, which R28 does not say). (2) `FieldEditor` holds `TakeFocus(now)`, `Touch(now)`, `CaretShown(now, focused)` and `NextBlink(now, focused)`; `WindowScene::OnKey` and `OnFocus` take the time, and `NoteEvent` starts the caret when the focused field or the window's keyboard focus changes (after each event, commit and first frame). (3) A blink is paced as a moving window is: `WantsFrame` includes `CaretDue` (the focused editor's caret is in the half the last frame did not draw), the frame is held to 16 ms, and `Worker::NextDeadline` is the later of `NextBlink` and the buffer's ready time, none while it does not blink, so an idle window with a settled caret has no timer (not chosen: polling every 16 ms while a field has the focus). (4) `FieldShown::caret_shown` leaves a hidden caret out of the frame and the selection in. (5) `WindowScene` keeps with each editor the text it last saw of its field; a commit that changes a field's text to a different one marks it set by the app, and the next frame, which has the new text's layout, calls `TextChanged` (not chosen: calling it at the commit, whose layout is of the old text). (6) `Worker::SendSceneEvents` writes each edit with `SceneTrees::ApplyEdit` and sends `edited` with the serial it gives; the demo-render loopback applies each `edited` to its mirror of the trees as the worker did | build batch 5, entries 5.6 and 5.7 (C18) |
| 2026-11-26 | Display core (`key_repeat`, `cursors`, `input_events`, `router`, `session`, `workers`, `display_model`), Display core edges (`keymap`), Scene worker core (`window_scene`, `worker`), Schemas, Gates and tests (`worker-render`) | Unattended decisions for key repeat, cursors and the controls case: (1) `KeyRepeat::Press(keycode, repeats, press, now)` takes the press to send again and gives it back from `OnTime`, and the next repeat is 33 ms after the one due, or after `now` when that is past (not chosen: a burst to catch up). (2) The model sends a repeat only to the window that had the keyboard when the key was pressed, and stops it when that window no longer has it or any `focus` false is sent (every such message goes through `SendTo`); a key typed to the card does not repeat, since R36 names `key` messages (not chosen: repeating the card's typing). (3) `KeyPress` gains `keycode` (the evdev code) and `repeats`, `KeyRelease` `keycode`; the worker's `key` gains `repeat` only, and the worker treats a repeat as a press, which `Interaction` already handles (a held Space presses the button once, Tab moves again). The fuzz seeds were rewritten: the processes seeds changed too, as they had not been since the interface went to version 2. (4) `worker.kdl` gains the enum `cursor-shape` and the message `cursor` (id 22, the spike's); `Worker` sends it from `SendCursor` after each event and frame when the shape under the pointer changes, and again to a new core channel after its handshake. The worker gives `text` while the hovered control is an enabled field, which `Interaction` already knows as its hover. (5) `cursors` holds the outlines as constant arrays, the diagonals the horizontal arrow turned 45 degrees, and `CursorBox` computes each shape's bounds as its outline grown by the border, which is the arrow's old rectangle for the arrow. `DrawCursor` and `CursorBounds` take the shape, with the arrow as default. `Session` keeps the shape and damages the old and new bounds at the pointer; `DisplayModel::UpdateCursor` works the shape out from `Router::CursorFor(hit, the window's shape)` after each input, `cursor` and window removal. `CursorFor` has no resize case yet (batch 6's resize parts). (6) `Window` keeps the worker's shape, and `WorkerState` ignores a `cursor` for a window the core removed and refuses one for a window not open. (7) The `controls` case resolves the frame with state and field callbacks in place of events, since one pointer cannot hover and press at once; the fields' editors are real `FieldEditor`s | build batch 5, entries 5.8 to 5.10 (C19) |
| 2026-11-26 | Display core (`input_events`, `scroll_input`, `router`, `session`, `workers`, `display_model`), Display core edges (`input`), Scene worker core (`scroller`, `worker`), Schemas | Unattended decisions for scroll events and the scroller: (1) `display-core/core/scroll_input` holds libinput's conversions as pure functions (`WheelScroll` keeps a wheel's v120 values, `PointScroll` turns a finger's or a continuous source's units into points, and a finger whose axes both read 0 is the `stop`; both round to the nearest and hold the value in `i32`), so `devices/input` only reads libinput's values (not chosen: converting inside the edge, which has no test). (2) The router sends a scroll only to the window whose content box is under the pointer: over the card, a title bar, a border or a close button no worker hears it, and it changes no grab, hover or focus (not chosen: sending it to the focused window). (3) `worker.kdl` gains the enum `scroll-source` and the message `scroll` (id 17, `dx` and `dy` `i32` with no bounds); until 6.3 gives the scene its target the `Worker` takes the message and does nothing with it. (4) `Scroller` is given its extent (`SetExtent`) and the theme's durations (`SetTiming`) by its owner, takes `scroll`'s amounts as the message gives them (a wheel's 120ths, a finger's and a continuous source's points, converted to units inside it), and takes the time in each call; `NextDeadline(now)` takes it too, as it must tell the hold from the fade. Its glide is the closed form of a speed that keeps 0.998 each millisecond, so the offset depends on the time alone and not on how often frames come (not chosen: stepping it at each frame); its speed is the finger's movement over the last 100 ms divided by 0.1 s. A further notch restarts the ease from the offset shown, to the old target plus 48 units, over a whole `motion.scroll`. The indicator holds 800 ms after the content stops or last moved, then fades linearly over `motion.fade` (not chosen: an eased fade, which the spec does not ask for). `Scroller::CanMove` takes the target of an ease as where the content is. (5) `WindowScene` owns the scrollers and the frame applies their offsets in 6.3, which first gives them something to move | build batch 6, entries 6.1 and 6.2 (C20) |
| 2026-11-26 | Scene worker core (`layout`, `scroller`, `frame`, `scene_draw`, `interaction`, `window_scene`, `worker`), Gates and tests (`worker-render`, `demo-render`) | Unattended decisions for what scrolls and the scroll bar: (1) `Layout::ContentHeight(node)` is a scroll's or list's content, from the `Placement` of the node: a scroll's child and its padding, a list's all its rows, built or not, and its padding; each frame gives each `Scroller` its extent from it (not chosen: the scroller reading the tree). (2) `ResolveFrame` takes `ScrollsOf` (offset, indicator, bar, thumb hover and pressed, by node): a scroll's children are based at its top-left less the offset, the placeholders follow it, and the band and the thumb are always in the frame for a node whose content is taller than it, so `Interaction` hit-tests them as drawn; the bar shows its track and its thumb (colour of its state, moving over `motion.state` through the node's fourth state slot, ends rounded by half its width) while shown or fading, the indicator otherwise, both as plain `ResolvedNode` values with transparent colours when hidden, and `DrawFrame` draws them in a second pass over everything else (not chosen: each over its own node's children only, which a later sibling would paint over). A change of them damages the node's whole shown box, as any difference of a node does (not chosen: only the rectangles of the bar). The indicator's thumb is a plain rectangle, the spec asking for no rounding of it. (3) `Interaction` keeps the pointer's place so that `ScrollTargets(frame)` gives the scrolls and lists under it, innermost first and the node whose band it is in first, and gives `Effects::reveal` (the node the focus moved to, by Tab, a press or the first field) and `Effects::bars` (`BarCall`: over, leave, begin, follow and end of a drag or a page, with the pointer's `y` in device pixels), which `WindowScene` applies to the scrollers; it counts the buttons held, and a press that begins with none held and outside every band keeps the pointer from the bands until every button is up, at which the band under the pointer has it again (not chosen: the band taking a press begun elsewhere when the pointer comes over it). A press of another button than the left in a band does nothing, and the bar holds the pointer for its left press: a drag or a page follows the motion wherever it goes and a leave changes nothing. (4) `WindowScene` owns one `Scroller` for each scroll or list, made and dropped at each commit with the node; `OnScroll` stops the glide of every scroll under the pointer, then gives the event to the first target that can move that way, a finger's gesture staying with the scroll it began on until its lift, which goes to that scroll wherever the pointer is; `Reveal` walks outward from the focused node through each scroll or list that holds it, scrolling each the least it must at once; `NextDeadline(now)` is the earliest of the caret's next change and each scroller's (an indicator or a bar about to fade, a held page), `Animating(now)` includes the scrollers', and `OnTime(now)` pages. `Worker` hands `scroll` to its window's scene, wakes each scene at `OnTime`, and takes `NextDeadline` from the scene. (5) `Scroller` repeats a held page once for each `OnTime` that finds it due, each due time 100 ms after the one before, and stops when the thumb at the offset the content is going to covers the pointer, or at the release; the drag's room is clamped at 0, so a thumb as long as its node holds the offset at 0; the bar shows while the pointer is over it or a press holds it, and for 800 ms after, then fades linearly over `motion.fade` as the indicator does. (6) `demo-boxes.txt` gains `list-thumb` for the 560 by 640 layout only, as the spec says, from the layout's list box, its content height and `Thumb` at offset 0, rounded out as the other boxes are; the `list` and `scroll bar` reference cases hold the frame's `ScrollShown` values in place of events, as `controls` does for the states | build batch 6, entries 6.3 and 6.4 (C21) |
| 2026-11-26 | Display core (`windows`, `router`, `session`, `workers`, `display_model`), Display core edges (`worker_channels`), Schemas | Unattended decisions for resizing in the core: (1) `Window` gains `min_width`, `min_height` and `resizable` from `window`, which gains the three fields (the minimum defaulting to 64); the shown buffer's size is read from the lease's view, so `Window` keeps no copy (not chosen: a `shown_size` field beside the lease, a second fact to keep). (2) `WindowStack` takes the scale, which it counts the device-pixel limits at, and `Resize` also sets the window's box and gives it; when the app connection's 64 Mi is the limit a corner gives up height first, a side its own length (not chosen: cutting both in proportion). A left edge dragged past the screen keeps 32 units of the title bar and then the minimum width (not chosen: the title bar over the minimum). (3) The router does the resize grab as it does a move: `WindowResized` is the event the model reads to send `resize`, and `ResizeGrab()` gives the edge the cursor keeps (not chosen: the model holding the grab). (4) `Session::DrawWindows` draws a frame that is not the box's size at the box's top left, cut to the box, over `window.background` (not chosen: scaling it to the box, as a frame of the box's size is drawn). (5) `ResizeState` lives in `workers.h` with `WorkerState`, in each window's `Open` record, so it goes with the window and the worker; `WindowSize` is its pair. `resized` is checked against the outstanding `resize`, ignored for a window the core removed, and drops the free buffers of the old size at once; one the core shows or replaces is dropped when it is returned or replaced, so nothing of the old size is kept (not chosen: counting old-size buffers apart). (6) `CoreOutput::Send` returns whether the connection took the message; the edge says no only for `EAGAIN`, and yes for a message it dropped for another reason or a worker with no channel, so the retry never loops on a message that can't be sent. A re-created window keeps its shown size, and the model sends `resize` when the new worker's `window` differs. None adds a dependency, a kernel feature or half a day | build batch 6, entries 6.5 and 6.6 (C22) |
| 2026-11-26 | Scene worker core (`window_buffers`, `worker`, `worker_output`), Gates and tests (`worker-sandboxed`, `cpu-renderer`) | Unattended decisions for the worker's resize and the `decorations 2` reference: (1) `WindowBuffers::Resize` empties the slots at the new size and gives back the buffers the core did not hold, which `Worker` closes at once; the held ones are kept in a `retiring` list that `Closed(id)` takes at the core's `release`, and `ReleaseAll` (a new core channel) and a window's removal give back and close those too (not chosen: a retiring flag on each slot, which a second resize before the release would overwrite). (2) `Worker` keeps each window's current size in units beside its scene, so a new core channel is told `window` at that size and a rescale makes buffers of it, and `window` carries the tree's minimum and `resizable` (not chosen: reading the size from the committed tree, which holds the creation size). (3) The order on the wire is `resized`, the two `buffer`s, then `frame`, and the app's `resized` goes through `AppOutbox` after them; a `resize` for a window the worker does not have is ignored, as a `pointer` is. (4) The frame pace of a window carries through a resize. (5) The `decorations 2` case draws the window with the mark, the title `Notes (not responding)`, and the four resize cursors over the desktop; the sandboxed test makes the window resizable and resizes it once, and passed when written because the worker's resize was built before it, its red run being the worker's unit tests. None adds a dependency, a kernel feature or half a day | build batch 6, entries 6.7 and 6.8 (C23) |
| 2026-11-26 | Scene worker core (`window_scene`), Gates and tests (`demo-render`, `worker-sandboxed`, `imagecmp`), Smoke test | Unattended decisions for the demo's references and boot 2's first rows: (1) the demo's reference cases are drawn in `demo-render` from the mirror of the committed scene through the worker's own layout, frame and renderer, with no control in any state and every scroll at its top; `demo narrow` also fails when a node passes its parent's box outside a list or scroll. Not chosen: a drawing taken from a real worker, which the fake output cannot give. (2) `imagecmp` already held `--only`, so only `--ignore` was added: its rectangles are taken out of the share and of every region. (3) Each demo row compares its buttons row, or the typed text from the field to the digits field, or the list, grown by 12 pixels so a focus ring is inside, in place of Count's box alone, because the count text and the echo are under the 0.5% share; every row leaves out `progress`, and with `UPDATE_REFERENCES=1` the steady-screen check is `imagecmp compare` with the whole screen as a region and those boxes ignored. Not chosen: a share only, which would not see a changed count. (4) `demo typing` leaves 100 ms between keys (`DEMO_KEY_GAP`): sent with no gap, the keys of a run in QEMU reached the field out of order (`HXlloe` for `HelXlo`). Not chosen: no gap, which made the reference wrong. (5) The sandboxed worker's first press on a field with no text found `EmptyLayout`'s function-local static, whose guard calls `gettid`, which the filter kills; the layout is now a `WindowScene` member, and `worker-sandboxed` types in a field under the filter. Not chosen: allowing `gettid`, which widens the filter. |
| 2026-11-26 | Smoke test | Unattended decisions for the freezing rows and Q4: (1) `demo frozen` waits for the record's `not-responding` while the press is held, within 8 seconds of the press, before it takes `frozen-pressed`, so the 8 seconds hold when references are taken (their caret waits would pass them); the table's order of checks is otherwise kept. Not chosen: the check last, which fails under `UPDATE_REFERENCES=1`. (2) `demo freeze button` counts its 15 seconds from the click. Not chosen: from the mark. (3) `frozen-marked`, `demo-resumed` and `killed-hover` compare the window's content with its title bar and a 12 pixel margin, where the mark and the overlay are, and leave out `progress`. (4) The record's `not-responding` is a state of its own to `smoke::await_state` and the record's line pattern. (5) Q4 is a step of its own, `worker frame times`, after `demo killed`, and `frame time` no longer prints the worker's lines. Not chosen: reading them in `frame time`, before the demo's rows. | build batch 7, entry 7.5 (C26) |
| 2026-11-26 | Gates and tests, Quality | Unattended decisions for the audit's Mull over the new code (entry 7.6): (1) the C++ programs whose test and source share a name were scored, 57 of them; the ones under 80% were brought over it with tests for the survivors that a behaviour reaches (key repeat's late repeat, `CannotStartAppMessage`, fallback faces and runs in `Fonts`, a zero maximum and a zero length in the layout, the window side limit) and with `equivalent-mutants.txt` lines, each with its ground, for eight mutants no input reaches differently (the toolkit's closing set, its non-blocking socket calls, and zero-duration motions). Not chosen: lowering the 80% floor, or excluding whole sources. (2) The test programs with no subject of the same name (`test_structure`, `test_text`, `test_types`, the demo's two render programs, the worker's `regions`, `text_paragraph` and `loop`) were not given one: no mutation score was taken for them, and this entry leaves them for a later task, to be scored by naming their sources in `TEST_SUBJECT_<program>`. (3) `process-helper-process/test_process_ops`, whose Mull run ends when a mutant of the sweep ends the runner at mutant 64 of 76, and `worker-sys/test_driver`, which times out in Mull's warm-up run, were not scored. (4) The seeds `make update-fuzz-seeds` writes did not change. | build batch 7, entry 7.6 (C26) |
| 2026-11-26 | Scene worker core | `WindowScene::EditField` edits over `LayFieldText`'s layout of the field's current text, and `OnKey` and `OnPointer` take the `Styling`; the 16 ms pacing limits frames only; the smoke test's typing rows send their keys with no gap (`DEMO_KEY_GAP` is gone), undoing decision (4) of the demo-references entry above | keyorder diagnosis (spec R34). Unattended decision: not chosen: resolving a frame after each edit (breaks R46's pacing); a per-field layout kept in `Editing` (a second copy to keep in step). |
| 2026-11-26 | Gates and tests, Quality | Unattended decisions for the audit's Mull, finishing entry 7.6 (the part its first change log row left): (1) `worker-sys/test_driver` timed out in Mull's 30-second warm-up run because the test helper `ReadVendored` read each font file a byte at a time (a loop of `emplace_back` under the sanitizers: about 2 seconds a case, 35 seconds in all); it reads a file as one block now, and the whole program runs in a few seconds. Not chosen: raising `MULL_TIMEOUT_MS`, which would have hidden the cost. (2) `driver.cc` and `loop.cc` are scored together by `test_driver` (`TEST_SUBJECT_worker-sys/test_driver`). The wait's arithmetic is `Driver::MillisecondsUntil(deadline, now)`, a static function with exact cases (it rounds up, never goes negative and is clamped to `INT_MAX` without the old overflow of `microseconds + 999`); three new cases cover the loop (a read of the core that is interrupted or finds nothing is made again; the app's connection is watched for writing only while the handler wants it written). Score 87.0% of 31 mutants; one is listed in `equivalent-mutants.txt` (`poll` with a timeout of -1 never gives 0). The four survivors are tests that need descriptor 0 for a channel or an `epoll_pwait` that fails with `EINTR`, which the fault script does not give. (3) `process-helper-process/test_process_ops` gave no score because the mutant `child != 0` for `fork`'s result in `EndEveryProcessWith` makes the process that calls it run the sweep's child and end with 0, while the tests went on in the process it forked: the mutation tester took that for a pass and went on to the next mutant with the first one's tests still running beside it, which together took the runner's machine over (a stopper of the test that spins a core also went on for ever). The test's `main` now runs the tests in a child and passes only when that child says it reached their end, then ends every orphan it was left; the stopper ends with its parent and after 20 seconds. Score 84.2% of 76 mutants, none excluded. Not chosen: listing the mutant in `equivalent-mutants.txt` (it is not equivalent: the caller is gone), or a `--pids-limit` on the audit's containers (it bounds the storm and ends the runner, but gives no score). (4) `TEST_SUBJECT_worker-core/test_text_layout` adds `text_paragraph.cc` (84.3% of 236) and `TEST_SUBJECT_toolkit-sys/test_socket_platform` adds `event_fd_waker.cc` and `steady_clock.cc` (100% of 4, 2 excluded). (5) The worker has no `regions.cc`: the first row's list named a source that does not exist. | fix of build batch 7, entry 7.6 (C26) |
| 2026-11-26 | Gates and tests, Quality | Unattended decisions for the Mull subjects of the toolkit and the demo, finishing entry 7.6: (1) The toolkit's core files `node_state`, `edits` and `widget_node` each have a test program of their own (`test_node_state`, `test_edits`, `test_widget_node`, in `src/libraries/org.solibre.toolkit/tests/core/`), whose default subject is the file of the same name: the public API's tests killed only half of `node_state`'s 28 mutants, and which ones depended on the widget the test used, so no API program could carry them. The new tests are the limits at their exact edges (a field's text 1,024 bytes, a placeholder and a label 256), the bytes of text each kind holds, where a child goes (last, or before a child, and the errors for a node that is not one and for `before` under a list), a list's rows (held, out of range, and the row count that must stay above the highest row held), what leaving takes away, the motions that stand (replaced by property, a transition and an animation apart, a zero transition and a stop taking theirs away), and the window's 256 KiB of text and its counts; scores 100% of 28, 100% of 2 and 100% of 1 mutants. (2) `looks.cc` joins `widget.cc` as the subject of `toolkit-api/test_widget` (`TEST_SUBJECT_toolkit-api/test_widget`); `test_structure` has `scroll_view`, `list`, `progress_bar` and `image`, `test_text` has `label`, `button` and `text_field`, `test_container` adds `box`, `column` and `row` to `container`, `test_application` adds `window` to `application`, and `test_demo_window` has `demo_window.cc`. These files are thin: Mull finds 0 to 2 mutants in each program's sources (a call that forwards, and few conditions), so their scores are 100% of 0 to 2 mutants. They are named so that a later change that adds a condition is scored; nothing is excluded. (3) `toolkit-core/test_types` and `demo-render/test_demo_worker` keep no subject: `types.h` has no source file, and `demo_window.cc` is scored by `test_demo_window`. (4) The key-order fix's sources were scored again, with no new test: `frame.cc` 82.9% of 123 mutants, `window_scene.cc` 91.1% of 34 and `worker.cc` 89.4% of 19. | fix of build batch 7, entry 7.6 (C26) |
| 2026-11-27 | Toolkit (`toolkit_core`, `list`), Scene worker core | Unattended decisions after review round 1: (1) a session's replay is split into transactions of at most `scene::kMaxChanges` (4,096) changes, each ending in a `commit`, parents before children and a list's `set-list` before its rows, so a window of more than about 2,000 nodes is replayed whole (not chosen: refusing the replay, which dropped the app). (2) `List::SetRowCount` below a built row drops the rows held at or past the count, with their `node-remove`s in the same transaction before the `set-list`, and accepts the count; `kRowsBelowChild` is no longer given by a public call (not chosen: refusing the count, which left the app to drop the rows first). | review round 1, fixes C1 |
| 2026-11-27 | Toolkit (`toolkit_core`) | `ToolkitCore::Flush` splits a turn's messages into transactions of at most 4,096 changes, each ending in a `commit`, with the same helper as the replay; removals are not refused, so a turn may pass the limit (not chosen: a reserve for removals) | rebuild-2 review: bug-reviewer 2 |
| 2026-11-27 | Toolkit (`edits`, `node_state`, `window_model`, `list`), Scene worker core (`scene_tree`) | Unattended decisions after review round 2: (1) `ReplaceChild` tests that the new child can take the old one's place (`NodeState::CheckReplacement`: `CheckJoin` with the old subtree's nodes, text and motions counted out and its `node-remove` counted in) before it releases the old child, so a refusal changes nothing and the restore path is gone (not chosen: re-adopting the old child, which fails whenever it is over half a transaction). (2) `List::SetRowCount` checks the transaction has room for the removals of the rows it drops and its own change before it drops any (not chosen: dropping first, which left a refusal with the rows gone). (3) `SceneTrees::EndAnimation` leaves the pending copy alone for a (node, property) the app sent an `animate` or `stop-animation` for since the last commit (`Pending::motion_sent`), equal to the ended one or not (not chosen: comparing values, which dropped an equal restart). | rebuild-2 review: bug-reviewer 1 to 3 |
| 2026-11-27 | Toolkit (`ports`, `toolkit_core`, `sys/`, `Application`), Demo | Unattended decisions after review round 1 (architecture-reviewer 1): the library no longer prints. `sys/diagnostics` is gone; `Received` gains `failure` and `Transport` a `Failure()` (empty by default), `ToolkitCore` keeps the first cause, `Application::LastFailure()` gives it, and the demo's `main` prints `demo: <cause>`. Not chosen: a diagnostics callback the app sets (a second way to the same line, with an order of calls to explain), or keeping the line on standard error as an option. The Messages table of the spec lists what the demo prints | review round 1: architecture-reviewer 1, spec-reviewer 10 |
| 2026-11-27 | Schemas (`protogen`), Toolkit (`values`, `node_state`, `window_model`), Scene rules (`values`) | Unattended decisions after review round 1 (architecture-reviewer 2, security-reviewer 1): `protogen` emits each field that has a range of its own (narrower than its type's; every string, list and memfd) as `inline constexpr Bounds k<Item><Field>{min, max}` in the generated header, and the toolkit's checks (`values`, `node_state`, `window_model`) read those, with no literal of their own; its spacing and duration limits are the scene's (`kMaxSpacing`, `kMaxDurationMs`), which parse the same text. The opacity byte has no range but its type's. Not chosen: scene predicates over the bounds (the scene's rules already hold the cross-field rules, and each bound is one field's). The scene's problem texts show the app's text with each byte below 0x20, 0x7F and each C1 control as `\xNN` (`Quoted`), so a console never takes it for commands or a forged line; `display-core`'s own `Escaped` stays, since the core may not include the scene (not chosen: moving both to `shared/`, which the scene rules forbid) | review round 1: architecture-reviewer 2, security-reviewer 1 |
| 2026-11-27 | Scene worker core (`motion`, `focus`, `scene_tree`, `worker`), Scene text (`fonts`), Toolkit (`widget`, `window`, `scroll_view`, `node_state`), Gates and tests (`audit`, `smoke-display`) | Unattended decisions for the audit's duplication check (Q1): the copies in the sources became one function each (`Animator::RunningAt` for the three `Shown`s, `StepFocus` for next and previous focus, `SetFlexNode` and `SetItem` for the node setters, `ShapeBuffer` for the two shapers, `detail::AsPlaced` for the typed `SetContent`, `smoke::wheel_over_list` and `smoke::frame_times_verdict`), and `Worker::Text()`, which only a test read, is gone (architecture-reviewer 7). What stays alike on purpose carries a `jscpd:ignore-start` marker with its reason: display-core's and the worker's UTF-8 decoders (the programs share only the protocol), include and `using` lists each file needs, and test setups repeated so each case reads alone. The audit's Mull containers get `--pids-limit 1024` and `--cpus` of four or the engine's count if fewer (not chosen: no limit, which let a runaway mutant take the Docker VM twice) | review rounds 1 and 2: audit-failures 2, architecture-reviewer 7, fix-mull |
| 2026-11-27 | Gates and tests (`audit`) | The audit's libudev, device-helper-folder and process-helper-process test runs read the gate's programs from `gate_folder`, which names the folder as `scripts/check` does: `build/obj/tests/gate` in a linked worktree and `gate-<id>` in the main checkout. They read `gate-<id>` everywhere, so in a worktree the programs were "not found" (audit-failures 4) | review round 1: audit-failures 4 |
| 2026-11-27 | Toolkit | `core/values` keeps each integer to the bounds of its own field of the interface (`Checked` takes them), `Transport::Failure` has no default, the rule mappings are checked against `scene::Rule::kCount`, `toolkit.map` says what its `detail` pattern does, and the open item of the widgets' private state is recorded | rebuild-3 review: architecture-reviewer 1, 2, 4, 7 and 8 |
| 2026-11-27 | Demo | `run_demo` holds the demo's run, so the lines it says and its status are tested (the demo's `main.cc` only passes the real sleep and standard error) | rebuild-3 review: spec-reviewer 3 |
| 2026-11-27 | Gates and tests (`gate-folder.sh`) | The gate's test folder is named in one place, `scripts/gate-folder.sh`, which `scripts/check` and `scripts/audit` both call with the checkout's suffix | rebuild-3 review: architecture-reviewer 5 |
| 2026-11-27 | Gates and tests | The repeated test setups became shared helpers and fixtures (`placed.h`, `harness.h`, `conformance.h`, `socket_ends.h` and the fixtures), so the duplication row above no longer lists them among the marked repeats. Markers remain only over include and `using` lists, the two UTF-8 decoders and the two constrained `SetContent` templates; the marker over `SetTransition` and `Animate` is gone, their shared target and duration parse being `SceneTrees::TargetAndDuration` | rebuild-3 review: spec-reviewer 1; rebuild-4 review: cleanliness-reviewer 1 |
| 2026-11-28 | Gates and tests (`audit`, `equivalent-mutants.txt`, `list`) | The audit's Mull containers get `--pids-limit 4096`, not 1024: a mutant of sandbox-check's case runner forks without end, and Mull needs a thread for each mutant, so `sandbox-sys/test_check` got no score at 512 processes and one run at 1024 (it scores 93.3% of 15 at 768 and above). Four excluded mutants moved to their current lines (grounds checked, unchanged), and `list.cc`'s room check for the drop (`dropped + 1`) has a test at the exact edge of the transaction | final audit, Q1 |
| 2026-12-07 | Boundary rules (`scene-include`) | `Now: text-editor` (design, Boundary rules): scene rules also allow the compiler's intrinsic headers `arm_neon.h`, `tmmintrin.h` and `cpuid.h` in `text_rope.cc` alone, for `IsText`'s vector validators | text-editor design-5 project-docs-reviewer 1 |
| 2026-12-08 | Boundary rules (`scene-include`) | `Now: text-editor`: the intrinsic headers are allowed in `text_check.cc` alone, where `IsText`'s vector validators moved, not in `text_rope.cc` | text-editor rebuild-1 project-docs-reviewer 2 |
| 2026-12-13 | Kind of software, Approach, Vendored libraries: `vendor/libraries/<folder>/`, `src/<kind>/<bundle>/`, Gates and tests, Testing, Change log | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
