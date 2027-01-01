# Spec: toolkit-demo

## Summary

The GUI completes milestone M1 of `docs/architecture/gui.md`: the widget
toolkit `org.solibre.toolkit`, and the demo app `org.solibre.demo` built on
it. Each scene worker gains a flexbox-like layout, multi-line text with
line breaking, bidi and font fallback, server-side visual states, keyboard
focus, scrolling with a draggable scroll bar and on-demand list rows,
transitions and timed animations, and the editing of single-line text
fields. The core gains window resizing, scroll events, key repeat, cursor
shapes and a mark for an app that stops answering. All of it runs in the
worker without the app, so a frozen app's button still lights up, its
field still takes typing, its list still scrolls and its window still
resizes and reflows. The native tests (R69) prove all of it; the smoke
freeze test proves that a frozen app's button still reacts, its field
still takes typing and its list still scrolls, and its not-responding mark
and its kill. The text clipboard
leaves M1 for a later task of its own (R1). The users are app authors, through the toolkit and its docs, the
desktop and later GUI tasks, and the developer through `make run` and
`make smoke-test`.

## Scope

**In scope:**

- `docs/architecture/gui.md`, changed first (R1) and settled last (R2).
- `src/services/org.solibre.display/`: the `app`, `worker` and `processes`
  interfaces' version 2,
  the worker's layout, text, states, focus, editing, scrolling, scroll bars,
  lists and animations, the core's resizing, scroll events, key repeat, cursors and
  not-responding mark, the process helper's start of the demo, the theme,
  the startup file, and the test client's port to version 2.
- `src/libraries/org.solibre.toolkit/` and `src/applications/org.solibre.demo/`, new bundles.
- The line-breaking and bidi libraries (R7), vendored as gui-toolchain's.
- Component docs and their `docs/README.md` entries (R66, R76), the
  Makefile, `scripts/check`, `scripts/audit`, the smoke test, the tests,
  references and fuzz seeds under `tests/`, the README, and the edits to
  earlier specs that R68 names.

**Out of scope:**

- The text clipboard, which comes in a later task of its own (R1), and
  drag and drop.
- The declarative layer over the toolkit's widgets, a later task (R51).
- M2: bindings, input methods and core crash survival.
- Multi-line text areas, undo, rich text, and an app-controlled text model.
  Now: text-editor R2 to R11, R44: multi-line text areas and undo, in the
  worker, with the app told the changes; rich text and an app-controlled
  text model stay out.
- Horizontal scrolling and scroll bars, rubber-band overscroll, and
  selection of list rows.
- Painting colour emoji (COLRv1), right-to-left mirroring of layouts, and
  localising the demo's strings.
- The core's window-level animations (opening, closing, minimising), a
  reduced-motion setting, snapping, tiling, minimising, and more than one
  screen.
- The desktop, its launcher and the manifest format beyond R4's three
  properties; starting apps other than the demo and the test client.
- Loading another theme or changing the scale while running.
- The screen-reader API; roles and labels are carried, not read (R27).

## Definitions

- **gui.md, display-core, scene-workers, seat-helper-split, gui-toolchain,
  filesystem-hierarchy, process-identities, console-shell, config-service:**
  as display-core defines them; "scene-workers R31" is its R31.
- **Core, worker, test client, process helper, app socket, app connection,
  core channel, window, content box, frame, unresponsive, protocol error,
  sync, scale, device pixel, logical unit, variant, offline match, screen
  match, the card, the record (`core/windows`), sealed buffer, started
  process:** as those specs define them.
- **Toolkit:** the library `org.solibre.toolkit`. **Demo:** the app
  `org.solibre.demo`. **App:** a process connected to the app socket.
- **Control:** a node of kind `button`, `field` or `list`
  ([Scene nodes](#scene-nodes)). **Focusable:** an enabled `button` or
  `field`.
  Now: text-editor R4: a `text-area` is a control too, and focusable while
  enabled.
  Now: canvas-slider R17: a `box` set `focusable`, as a slider's is, is a
  control too, and focusable while enabled; a press on it moves no focus.
- **States:** a control is `disabled` while its `enabled` is false;
  `pressed` from a left press on it (for a button, also Space or Enter
  while it has focus) until the release; `hover` while the pointer is over its box and no other
  window or control holds the pointer (scene-workers R38); `focus` while it
  is its window's focused control and the window has keyboard focus.
- **Grapheme, segment, word:** an extended grapheme cluster and a word
  segment, by Unicode's UAX #29 boundaries as the line-breaking library
  gives them (R7); a word is a segment holding a letter or digit (General
  Category L or N); other segments, such as spaces and punctuation, are
  not words.
- **Edit:** a change to a field's text that the worker made from input
  (R33 to R36). Each field's edits are numbered from 1 by its **serial**.
- **Ping:** the worker's `ping <n>` to its app, **answered** by `pong <n>`.
- **Not responding:** the state of an app with a ping unanswered for 5
  seconds (R48). It differs from scene-workers' unresponsive, which is the
  worker's or the app's end.
- **Thumb:** the part of a scroll or list node's indicator (R40) or scroll
  bar (R72) that shows its offset: as long as the node's height times the
  share of its content shown, at least 24 units but never longer than the
  node, with its top below the
  node's top by the node's height less the thumb's length, times the
  offset, divided by the content's height less the node's.
  Now: canvas-slider R21: the length of the bar's track takes the node's
  height's place in the thumb's length and room, and is shorter than the node
  when a two-way view shows both bars; a bar along the bottom uses widths.
- **Decimal:** an optional `-`, one or more ASCII digits, then optionally
  `.` and one or more digits, such as `12` or `-0.5`; no `+`, exponent,
  space, `nan` or `inf`. Every decimal in this spec's values is one.
- **Motion duration:** a duration the theme gives through a role
  ([Theme additions](#theme-additions)).
- **Boot 1, boot 2:** the smoke test's first boot, at 1280 × 800 and scale
  1, and its second, at 2560 × 1600 and scale 2 (display-core R43).

## Requirements

### Documents first

- **R1:** The task's first commit changes only gui.md, and is made before
  any other change of the task: Task sequence row 5's Delivers drops "the
  clipboard", and the table gains no row; M1's "basic typing and the text
  clipboard" becomes "basic typing and editing"; and Protocol's "The text
  clipboard is in M1." becomes "The text clipboard comes later, in a task
  of its own.", the sentence on drag and drop staying as it is.
- **R2:** At the end of the task, gui.md also says: the not-responding
  timeout is 5 seconds, with the mark of [Decorations](#decorations), and
  its Open items line goes; "Text and fonts" names R7's libraries; M1's
  demo line lists [Demo window](#demo-window)'s parts in a resizable
  window; and "Scene and theme model" says layout follows R12.

### Bundles and starting the demo

- **R3:** The toolkit is a shared library in the library bundle
  `org.solibre.toolkit`, ABI 0, built from `src/libraries/org.solibre.toolkit/` with
  gui-toolchain's flags, linking only musl and the C++ runtime. It meets
  gui-toolchain R40 as `display-worker` does, and its bundle gui-toolchain
  R35.
  Now: source-layout R26: a library's manifest also holds its library node.
  Now: app-framework R6: the toolkit also links the undo library
  (`libsolibre-undo.so.0`), which every app that links the toolkit finds.
- **R4:** The demo is the program `demo` in the built-in app bundle
  `/system/current/applications/demo.app/`, built from
  `src/applications/org.solibre.demo/`, linking the toolkit, and meets gui-toolchain
  R40. Its `manifest.kdl` holds
  one node, `app id="org.solibre.demo" name="Demo" entry="demo"`; nothing
  reads it at run time in M1, and the gate checks it parses with our KDL
  parser and that `entry` names the program.
  Now: desktop R5, R6: the core reads it at its start, as it reads every
  app's manifest.
  Now: desktop R57: it is `app id="org.solibre.demo" name="Toolkit Demo"
  entry="demo" icon="demo"`, and the gate checks it by the Manifest rules.
- **R5:** The startup file (scene-workers' [Startup file](../scene-workers/spec.md#startup-file))
  also takes the node `app "org.solibre.demo"`, at most once and counted
  in its at most 8 nodes; an `app` node with any other argument makes the
  file invalid (`invalid startup file`). The core
  starts it as R20 there starts a test client, through `start-app` with
  `program` `demo`. The shipped `startup.kdl` holds only that node.
  Now: desktop R32, Startup file: an `app` node takes any found app's id,
  once per id, and the core starts it through its activation (desktop R17),
  which uses `start-bundle`; the shipped `startup.kdl` holds only `desktop`.
- **R6:** The process helper's `start-app` ([Process interface](#process-interface))
  takes `program`: `test-client` starts the test client with its title, as
  scene-workers R10 says, and an empty `title` with it gives `EINVAL`;
  `demo` starts `/system/current/applications/demo.app/demo` as `app` (a
  started process) with no argument, and a non-empty `title` with it gives
  `EINVAL`. It starts no other program.
  Now: desktop R10, R12: `start-app` is `start-test-client`, without
  `program`, and the demo is started through `start-bundle` like any app.
- **R7:** libunibreak (line, word and grapheme breaks) and SheenBidi (bidi)
  are vendored pristine as [Vendored libraries](#vendored-libraries) says,
  each fetched as gui-toolchain R7 says and verified by SHA-256, built from
  source with the toolchain as a shared library in its own library bundle
  with its licence files, and linked by the worker only. gui-toolchain R10,
  R34, R35 and R40 hold for them.

### App interface version 2

- **R8:** The `app`, `worker` and `processes` interfaces become version 2,
  the only version each side speaks, with the messages of
  [App interface](#app-interface), [Worker interface](#worker-interface)
  and [Process interface](#process-interface). scene-workers' and
  seat-helper-split's rules for version 1 hold for version 2 unless this
  spec changes them.
  Now: desktop R10 to R12, R34, R42: `processes`, `app` and `worker` are
  version 3.
- **R9:** The test client speaks version 2 and answers each `ping` with its
  `pong`. Its window is created with
  `resizable` false, its root has `direction` `none`, and it draws exactly
  as scene-workers' [Test client window](../scene-workers/spec.md#test-client-window)
  says, so the references of boot 1 are unchanged.
  Now: desktop R42: the test client speaks version 3, still an
  unidentified connection (desktop R8), started by `start-test-client`.
- **R10:** The worker keeps the node kinds and properties of
  [Scene nodes](#scene-nodes), and holds the [Tree rules](#tree-rules) and
  [Limits](#limits) added here as scene-workers R24 and R32 hold theirs.

### Layout

- **R11:** At each commit or resize, the worker lays out each
  window whose tree or size changed before it draws, and redraws only the
  nodes whose box, properties or state changed, as scene-workers R26 and
  R27 say.
- **R12:** A box with `direction` `row` or `column` places its children as
  CSS Flexible Box Layout Level 1 does for a flex container with
  `flex-wrap: nowrap` and the properties of
  [Layout properties](#layout-properties), mapped as that table says. With
  `direction` `none`, each child is placed at its `x` and `y`, measured from
  the box's top-left inside its padding, at its `width` and `height`,
  `auto` taking its content size, as version 1 did.
- **R13:** A node's content size, which `auto` takes, is, by kind:
  - a box or button of `direction` `row` or `column`: CSS's max-content
    size of its children, gaps and padding;
  - a box or button of `direction` `none`: the furthest right and bottom
    edges of its children (R12), plus its padding on all four sides;
  - a `scroll` or `list`: its padding alone;
  - a `text`: its widest line's advance by its lines' total height, each
    line as high as its font's ascender less its descender; with `wrap`
    `words`, its height follows the width layout gives it (R16). An empty
    text has one line's height and no width;
  - a `field`: its placeholder's advance by one line of its font, plus its
    padding;
  - a `surface`: its pixels' width and height in units, 0 by 0 with none;
    a `region`: 0 by 0.

  A text's lines are centred on its box's height, as version 1's one line
  was, or start at its top when they are taller than it; each line's
  baseline is its font's ascender below the line's top. A field's line is
  centred on its box less its padding.
- **R14:** Positions and sizes are computed in logical units and drawn at
  the scale with each box's edges rounded to the nearest device pixel,
  halves up, so two touching boxes never overlap or leave a gap.
- **R15:** A child that overflows its box draws outside it unless the box
  has `clip`; the window clips everything to the content box.

### Text

- **R16:** With `wrap` `words`, a text breaks its lines only at the
  line-break opportunities of UAX #14, and at mandatory breaks (U+000A and
  the others UAX #14 names). A run between two opportunities that is wider
  than the line breaks between graphemes. With `wrap` `none`, only mandatory breaks start new lines.
- **R17:** A text with `max-lines` n > 0 shows at most n lines. With
  `overflow` `ellipsis`, a text cut by `max-lines` ends its last shown line
  with `…` (U+2026), and with `wrap` `none` each line wider than the box
  ends with it, in both after the last whole grapheme that leaves room for
  it; with `clip`, it is clipped to its box.
- **R18:** Each paragraph is ordered by UAX #9, its base direction that of
  its first strong character (left to right when it has none). `align`
  `start` and `end` mean the left and right edges of a left-to-right
  paragraph and the right and left of a right-to-left one; `centre` centres
  each line.
- **R19:** Each grapheme is drawn in the first font of its node's font, then
  the theme's `fallback` fonts in order ([Theme additions](#theme-additions)),
  that maps every code point of it, a fallback at the node's font's size
  and weight; with none, in the node's font (its `.notdef`). Runs of one font, script and direction are shaped together by
  HarfBuzz. A grapheme that only Noto Color Emoji maps keeps that font's
  advance and draws nothing.

### Visual states and focus

- **R20:** A node that is a control or lies inside one resolves each colour
  role `R` it names, at drawing time, as the first of `R.disabled`,
  `R.pressed`, `R.hover` and `R.focus` that the theme defines and whose
  state the control is in, else `R`. A role nested in two controls follows
  the innermost. The [Tokens](#tokens) order then applies to the role
  found.
- **R21:** A left press on an enabled button sends `region` `pressed`; its
  release sends `released`, then `clicked` when the pointer is still over
  the button. While the press holds and the pointer is off the button, it
  is not `pressed`. A disabled control sends nothing and takes no focus. A
  press whose control is removed or disabled before its release sends
  nothing more.
- **R22:** A left press on a field focuses it. A press on a button doesn't
  move the focus. A press on neither, in the content box, leaves the focus
  where it was.
  Now: files-app R44: the worker also tells the app of each field's gain or
  loss with `field-focus`.
- **R23:** Tab moves the focus to the next focusable node in tree order,
  Shift+Tab to the previous, each wrapping round; from no focus, Tab goes to
  the first and Shift+Tab to the last. When a window first gains keyboard
  focus, its first field in tree order, if any, takes the focus. When the
  focused control is removed (a dropped list row included) or disabled,
  the window has no focused control until a press or Tab gives it one.
  Now: text-editor R4, R5: a text area is focusable; Tab on a focused one
  inserts U+0009, and Shift+Tab moves the focus back.
  Now: files-app R37, R42, R43: a field's `Focus()` or `Window::ClearFocus()`
  also moves the focus, and a field may stay out of the first focus.
  Now: spreadsheet R20, R21, R34: a grid is focusable and a window's first
  focus is its first enabled grid; Tab and Shift+Tab move no focus on a
  focused grid or on the fields of an open grid edit, and a grid's edit field
  takes no focus by traversal while no edit is open in it.
  Now: toolkit-showcase R31: a stack sidebar's search field takes no first
  focus, so the window's first focus is its first field outside the sidebar.
  Now: grid-cell-editor R3: the grid's cell editor takes no focus by traversal
  while no edit is open in it, as its edit field did.
- **R24:** A focused control has a ring drawn 2 units outside its box, 2
  units wide, in `focus.ring`, following its radius plus 2.

  Now: toolkit-showcase R45, Stock widgets: `focus.ring` and
  `field.border.focus` are the one theme token `focus`, orange (`#c85a00`
  light, `#f5a04a` dark), in every window.

  Now: toolkit-polish R21, R53, R55: a focused grid with a selected cell draws
  no ring, its selected cell's outline being its focus indicator; a ring
  around a container is rounded, at its radius plus 2, only at the
  container's rounded corners; and a widget whose app turned its focus ring
  off draws none.
  Now: grid-cell-editor R5, R7: a grid's cell editor draws no ring; the selected
  cell's outline marks the cell being edited.
  Now: grid-editor-follow-ups R14, R18: the outline marks the whole grown cell
  editor, which grows right to its text's width up to the limit edge.
  Now: canvas-slider R17: a focused slider's ring is drawn around its knob, the
  box in the slider that takes the ring.
- **R25:** Space or Enter on a focused button presses it until that key's
  release, sending `pressed` at the key's press, and `released` and
  `clicked` at its release, as a pointer click does. When the focus leaves
  the button or its window loses keyboard focus before that release, the
  press ends there with `released` and no `clicked`; when the button is
  removed or disabled first, it sends nothing more (R21). Enter on a
  focused field sends `submitted`.
  Now: spreadsheet R20: Enter and Shift+Enter on the fields of an open grid
  edit send no `submitted`; the grid's editor takes them.
- **R26:** These keys are taken, and don't go to the app as `key`, nor do
  their repeats and releases: Tab and Shift+Tab in a window with a
  focusable node; on a focused field, printable text (R30), Enter and
  [Field keys](#field-keys); on a focused button, Space and Enter. Every
  other key goes to the app.
  Now: text-editor R5, R42, R43: a focused text area takes printable text,
  Enter, Tab and the keys of Text keys, and a focused field takes Text keys
  in place of Field keys; a Ctrl combination, and text typed with Super or
  Alt held, goes to the app.
  Now: system-settings R12: on a focused switch, Space is also taken, and
  Enter is not.
  Now: spreadsheet R20, R34: on a focused grid, the keys of spreadsheet R16
  (Shift with an arrow excepted), printable text, BackSpace, Delete, F2 and
  Escape are taken; on the fields of an open grid edit, Enter, Shift+Enter,
  Tab, Shift+Tab, Escape, Up and Down are taken, and go to the grid's editor.
  Now: toolkit-showcase R4, R24: on a focused checkbox, radio group, sidebar
  list or select, the keys those widgets take (Space, the arrows, Home and
  End) are taken too, and go to that widget.
  Now: canvas-slider R16: on a focused slider with no modifier held, Left,
  Right, Up, Down, Page Up, Page Down, Home and End are taken too, and set its
  value.
  Now: controls-state-in-app-part-1 R11, R13: on a focused radio option, Up,
  Down, Left and Right go to the app as `key`, which selects by them, reaching
  neither the window's `OnKey` nor a list; Space is taken and sends nothing.
  Now: basic-widgets R23: on a number field's focused field, Up and Down with
  no modifier are taken too, and step its value.
- **R27:** Every node's `role` is one of [Accessibility roles](#accessibility-roles)
  or empty; another is a protocol error. The toolkit sets every widget's
  role and its label as that table says.

### Text editing

- **R28:** A focused field shows a caret, 1 unit wide and as high as its
  font's line, in `field.caret`, at the edge of the grapheme it follows in
  visual order. The caret is shown for 500 ms and hidden for 500 ms in turn
  while the window has keyboard focus, starting shown when the field takes
  the focus (a key or a pointer event does not restart that turn), and
  stays shown, until the next key or pointer event to the
  window, once 10 seconds have passed since the later of the last such
  event and the field taking the focus.
  Now: file-tracking R39, R44 to R46: the toolkit edits the field and places
  its caret by the worker's layout; the worker draws the caret and keeps
  blinking it while the app is hung.
- **R29:** A selection is drawn behind its text in `field.selection`. Typing
  replaces the selection. Any edit or caret move without Shift clears it.
- **R30:** A key press whose text is printable (display-core R23's rule)
  inserts that text at the caret, unless the field would then hold more
  than its `max-length` code points or 1,024 bytes, when nothing changes.
  Now: text-editor R5, R42: printable text typed with Super or Alt held
  (not AltGr) is not inserted and goes to the app.
  Now: file-tracking R39, R44 to R46: the toolkit's text input inserts the text into its copy of the field, and the worker draws; R31 to R34 are the same.
- **R31:** The keys of [Field keys](#field-keys) act as that table says,
  each moving by graphemes in logical order; Shift with a move extends the
  selection from where it began.
  Now: text-editor R42: Text keys replace Field keys, Super and Alt in
  place of Ctrl, and Super+Z and Super+Shift+Z undo and redo (R44).
- **R32:** A left press in a field puts the caret at the grapheme boundary
  nearest the pointer; moving with the button held selects from there to the
  boundary nearest the pointer; a second press within 500 ms and 4 units of
  the first selects the segment under it, a word or not; Shift with a
  press extends the
  selection to the boundary nearest the pointer.
- **R33:** A field whose text is wider than its box scrolls it sideways, the
  least it must, to keep the caret inside the box less its padding.
- **R34:** Each edit is shown in the next frame without the app. Each key
  or pointer event of a field edits the text the event before it left, over
  a layout of that text, however soon it comes after another and whatever
  R46's pacing has let the last frame show: keys handled within one frame
  interval apply in the order they came (R30, R31). The worker
  then sends `edited` with the field's whole text and the edit's serial.
  While the app connection can't take it, the worker keeps only the newest
  `edited` of each field, and sends it once the connection can.
  Now: spreadsheet R34: it also keeps a grid's events in order, up to 4,096,
  a selection move or a pending text replacing the one just before it for
  the grid, and the newest `cells-set` or `cells-refused` of each grid.
- **R35:** A `set-field` whose `seen` is the field's latest serial (or 0
  while it has had no edit) sets its text, putting the caret at the end and
  clearing the selection when the text differs; with an older `seen`, its
  `text` is ignored and its other properties apply, the field keeping its
  text even past a lower `max-length`. A newer `seen` is a protocol error.
  So an app amends or rejects an edit by setting the text with that edit's
  serial.
  Now: file-tracking R33, R39: the toolkit applies a set to its own copy of the field, and `kNoMemory` (its value unchanged; `kStale` stays declared, never given) replaces `stale` as the refusal.
- **R36:** Every key the keymap marks as repeating, held 500 ms, repeats
  every 33 ms until its release, another key's press or the loss of
  keyboard focus; the core sends each repeat as `key` with `repeat` true,
  to the window that had the keyboard when the key was pressed. A key typed
  to the core's card does not repeat.
  Now: system-settings R9: there is no card; a key typed with no window
  focused goes to no worker.

### Scrolling and lists

- **R37:** The core sends the worker of the window under the pointer each
  scroll event libinput gives (wheel, finger and continuous sources), as
  `scroll`, whichever window has keyboard focus.
- **R38:** A scroll event over a `scroll` or `list` node moves the innermost
  one under the pointer that can move that way; its content's offset stays
  from 0 to the content's height less the node's own. A wheel notch (120
  of `dy`) moves it 48 units, a part of a notch its share, eased out over
  `motion.scroll`, a further notch adding to the target. Finger and continuous events move it by their amount at once.
  Now: canvas-slider R20 to R22: a two-way `scroll` node scrolls across too, by
  the same rules, its offset across from 0 to its content's width less its own,
  and a finger or continuous event moves both axes at once. With Shift held, a
  wheel notch that is only vertical scrolls the innermost two-way view or grid
  that can move that way across, down going right and up left, and never one
  down or up while a two-way view or grid is under the pointer.
- **R39:** When a finger scroll stops at a speed of at least 100 units per
  second, measured over its last 100 ms, the content glides on at a speed
  that is multiplied by 0.998 each millisecond, until it falls below 20
  units per second or the content reaches an end. Any scroll event or
  press in the node stops the glide.
- **R40:** While a scroll or list node moves, and for 800 ms after, it shows
  an indicator, its thumb 4 units wide and 2 units in from its right edge,
  in `scroll.indicator`; it then fades out over `motion.fade`. While the
  node's scroll bar is shown or fading (R72), the bar is drawn instead.
  Now: canvas-slider R21: a two-way view also shows an indicator along its
  bottom edge while it moves across, and each indicator stops short of the
  corner square where two bars would meet.
- **R41:** When the focus moves to a node inside a scroll or list node that
  doesn't show all of it, the node scrolls the least it must to show it.
  Now: canvas-slider R21: a two-way view does so on both axes.
- **R42:** A list node's content is `rows` rows of `row-height` each; the
  app supplies row `i` as a child added with that `row`. The worker sends
  `rows-wanted` with the first and last rows from one list height above the
  shown rows to one below, whenever that range holds a row the worker
  doesn't hold and either differs from the last range it sent or a commit
  since that send changed the list's `rows` or removed a row, keeping only the
  newest while the app connection can't take it. A row the worker doesn't
  hold is drawn as a box in `list.row.placeholder`.
- **R72:** A scroll or list node whose content is taller than it has a
  **scroll bar**: the band of the node's full height and `scroll.bar.width`
  wide at its right edge. The bar is shown while the pointer is over it or
  a press that began on it holds, and for 800 ms after, then fades out over
  `motion.fade`. Shown, it draws a track filling the band in
  `scroll.bar.track`, and over it the thumb, `scroll.bar.width` less 4 units
  wide and 2 units in from the node's right edge, its ends rounded by half
  its width, in `scroll.bar.thumb`: `scroll.bar.thumb.hover` while the
  pointer is over the thumb and no press holds, and
  `scroll.bar.thumb.pressed` while a drag (R74) holds, each change moving
  over `motion.state` as R43 says.
  Now: canvas-slider R21: a two-way view whose content is wider than it also
  has a bar along its bottom edge; an axis whose content fits has none. With
  both bars, each stops short of the corner square where they would meet, which
  belongs to neither.
- **R73:** The bar's band takes the pointer whether the bar is shown or
  not: a press in it goes to the bar and no node under it, and no node
  under it is hovered while the pointer is in it. A press that began
  outside the band keeps the pointer until its release, the band taking
  none of it. A press of another button than the left does nothing there. A scroll event over it scrolls its node
  as R38 says. The cursor over it is the arrow.
  Now: canvas-slider R21: a two-way view's bar along its bottom takes the
  pointer in the same way.
- **R74:** A left press on the thumb, then motion, drags it: until the
  release, wherever the pointer goes, the thumb moves by the pointer's
  vertical motion, keeping the point pressed under the pointer as far as the
  thumb can go, and the content's offset follows the thumb at once, as
  Thumb defines it. The press stops a glide or an eased scroll.
  Now: canvas-slider R21: the thumb of the bar along the bottom follows the
  pointer's horizontal motion, in the same way.
  Now: canvas-slider R9: a core restart ends the drag too, since the release
  is lost.
- **R75:** A left press in the track above or below the thumb moves the
  content one page, the node's height less 48 units, towards the pointer,
  eased over `motion.scroll` as a wheel notch is (R38). Held 500 ms, it
  moves one more page every 100 ms until the thumb covers the pointer or
  the release.
  Now: canvas-slider R21: a press in the track of the bar along the bottom,
  left or right of its thumb, pages across, by the view's width less 48 units.
  Now: canvas-slider R9: a core restart ends a held page too, since the
  release is lost.

### Animation

- **R43:** When a commit changes a property that has a transition
  (`set-transition`), the shown value moves from what was shown to the new
  value over the transition's duration with its easing. A change of state
  (R20) moves its colours the same way over `motion.state`, eased out.
- **R44:** `animate` runs the property from `from` to `to` over its
  duration with its easing, `repeat` times (0 for ever), each second run
  backwards when `alternate` is set, starting at the commit that adds it.
  While it runs, it sets the shown value, and a commit that changes the
  property only changes what is shown once it ends, with no transition.
  Another `animate` of the property replaces it; the end of its last run,
  `stop-animation` or the node's removal ends it, the property then showing
  its committed value at once. An `animate` of `duration` 0 ends at the
  commit that adds it.
- **R45:** Easings are CSS's `linear`, `ease-in`, `ease-out` and
  `ease-in-out` cubic Béziers. Colours move channel by channel, alpha
  included; offsets and opacity as numbers.
- **R46:** A window with a running transition, animation, eased scroll,
  glide, fade or blinking caret (R28) gets at most one frame every 16 ms,
  each drawn only into a buffer the core has released. With none running
  and nothing else changed, the worker draws no frame, and its only timers
  are R40's and R72's 800 ms, R48's 5 seconds and R75's repeats while each
  runs, so the core's `idle core` row holds.

### Windows

- **R47:** A left press in a resizable window's resize area
  ([Decorations](#decorations)), then motion, resizes the window from that
  edge or corner by the pointer's motion until the release, keeping it
  between its minimum (`min-width`, `min-height`) and 4096 units, its
  device pixels within [Limits](#limits), its app connection's 64 Mi in all
  included, and at least 32 units of its
  title bar on screen as scene-workers R40 keeps them. The core sends `resize` with the
  newest size whenever the worker has answered the last `resize` with
  `resized`; a `resize` the worker's connection can't take at once is not
  outstanding, and the newest size is sent within 16 ms of the refused
  send, with no other try before then and none when the size is back to
  the one last sent; the content box shows the worker's latest frame at its top
  left, with `window.background` where it doesn't reach, until a frame of
  the new size arrives. The worker lays out and draws at the new size, and
  sends its app `resized`, keeping only the newest while the app connection
  can't take it. When a new worker creates a window again (scene-workers
  R47) at another size than the core shows, the window keeps the shown size
  and the core sends `resize` to it.
- **R48:** Each event the worker handles (a message from the core or the
  app, or a timer) that has it send its app any message but `ping` makes a
  ping due, to follow that event's last message. A due ping is sent at once
  while no ping is outstanding, else as soon as the outstanding one is
  answered, one due ping standing for any number. A ping the app
  connection can't take at once is kept, not dropped, and sent once it
  can. A ping is outstanding from when it was sent or kept, and one
  unanswered for 5 seconds from then makes the worker send the core
  `not-responding`; its answer, `responding`. So, with R53, an app whose
  event loop doesn't come back within 5 seconds of a message from the
  worker is marked, the demo's freeze button included. Once the app is gone
  (scene-workers R31), the worker sends no ping and no `not-responding`. While
  not responding, the core draws the app's windows with the not-responding
  mark ([Decorations](#decorations)), the record gives them state
  `not-responding`, and the core prints
  `display-core: app of worker <pid> is not responding`.
  Now: steadier-speed-checks R19, R21: a `pong` may also answer the oldest
  settle ping, which the worker sends on `settle`. Settle pings are never the
  watch's ping: they make no ping due, and neither start nor end the 5 s
  watch.
- **R49:** While the app is not responding, stopped or gone (scene-workers
  R31), every behaviour of R11 to R47 and R72 to R75 goes on in its
  windows, and its
  windows close as scene-workers R40 and R41 say.
  Now: file-tracking R46: the keys of a hung app's fields wait for it in order; drawing, scrolling and blinking go on.
  Now: text-editor R11: the text area's behaviours of R2 to R10 and R45
  also go on.
  Now: toolkit-parts R11, R12: its panel windows and dialogs stay where the
  display holds them, and a panel window stays hidden while the app is not
  the focused app.
- **R50:** The cursor is the arrow, but over a resize area the core draws
  the two-headed arrow of [Cursors](#cursors) for its edge or corner, kept
  during the resize, and over an enabled field the worker's `cursor` `text`
  makes it the I-beam.
  Now: text-editor R4: also over an enabled text area but for its scroll
  bar.
  Now: toolkit-parts R74: over an enabled link the worker's `cursor`
  `pointer` makes it the pointing hand of [Cursors](#cursors).

### Toolkit

- **R51:** The toolkit offers the classes and calls of
  [Toolkit API](#toolkit-api), in C++23 headers under
  `src/libraries/org.solibre.toolkit/include/solibre/toolkit/`, as retained widget
  objects with stable identity: each widget object is one node from its
  creation to its removal, through sessions (R54), and each of its
  properties and children is changed only through its own calls, so a
  later task's declarative layer can build and update widgets through this
  API unchanged.
- **R52:** Every change an app makes between two returns to the toolkit's
  event loop is sent as one transaction, ending in one `commit`, and none is
  sent when nothing changed. A turn whose messages pass the 4,096 a
  transaction may hold (removals cannot be refused, so they may) is sent as
  several, each ending in a `commit`, none over the limit.
- **R53:** The toolkit answers each `ping` from its event loop in its place
  among the messages it reads: after the callbacks of every message
  received before it, and before those of any after it. So an app busy in
  a callback is not answering.
- **R54:** On a `session` other than 0 (scene-workers R23), the toolkit
  creates every window again, at the size of its latest `resized` (its
  creation size until one comes), with its widgets' current state in one
  transaction (or, when the whole is more than the 4,096 changes one
  transaction may hold, in as many as it takes, each ending in a `commit`),
  with nothing from the app. A new worker's fields have had no
  edit, so each `set-field` of that transaction has `seen` 0 (R35).
  Now: desktop R50: the app's menus and `set-app` are sent again in these
  transactions, after the windows' messages.
  Now: spreadsheet R33: a grid's cells are sent again, every one as the app
  last set it, and its selection as last heard, with a grid's calls and the
  serial it had heard dropped, since the new worker knows none of them.
- **R55:** Callbacks run on the thread that runs `Application::Run`; every
  call but `Application::Post` must come from that thread. `Post` may come
  from any thread and runs its function on that thread, in order.
- **R56:** A call that would break a rule of [Tree rules](#tree-rules) or
  [Limits](#limits) returns the error of [Toolkit API](#toolkit-api) and
  changes nothing, so the toolkit never sends what the worker rejects.
- **R57:** `Run` returns 0 once the last window is closed by the app or by
  its close button, 1 when the connection fails or ends, and the code
  `Quit` gives. When it gave 1 because the connection failed, the toolkit
  keeps the cause, and `Application::LastFailure()` gives it as a line to
  print (empty when the connection ended in order). The library never
  prints; the demo does, as `demo: <cause>`.
  Now: desktop R46: `Run` no longer returns 0 once the last window is closed;
  the rest of this requirement stands.

### Demo

- **R58:** The demo connects through the toolkit and shows
  [Demo window](#demo-window). Its count button adds 1 to the count;
  its field's text is echoed in the label below it; its digits field
  amends each edit to the ASCII digits it holds, dropping every other
  character (R35); its freeze button blocks the event loop for
  10 seconds; it supplies the list rows the worker wants; and closing the
  window exits 0.
  Now: toolkit-parts R57, R62, R75: it runs through `RunApplication`; its
  count button registers the undo step `Count`; the `Parts` tab and its
  windows are [Demo window](#demo-window)'s.
  Now: desktop R46, R58: closing the window no longer exits the demo; on
  `reopen` it opens its window again in its initial state.
- **R59:** The demo uses only the toolkit's public API.

### Theme

- **R60:** The shipped theme gains the tokens, roles and `fallback` nodes of
  [Theme additions](#theme-additions); display-core's and scene-workers'
  theme rules hold with that section's changes.

### Build, docs and documents

- **R61:** The edition image gains exactly the entries in
  [Edition layout](#edition-layout).
  `tests/build/edition_image.bats` checks them.
  Now: mutation-scope R36.
- **R62:** A no-change build runs no step of the toolkit, the demo or R7's
  libraries; editing a toolkit source rebuilds the toolkit and relinks only
  what links it.
- **R63:** `make run` ends showing the demo's window over the card, with
  every behaviour of R11 to R58 but R39 (QEMU's mouse gives no finger
  scrolls), and of R72 to R75, working under the host's mouse and
  keyboard.
  Now: desktop R63, R70 (`make run` ends showing the desktop, and the demo's
  window opens from its tile in the dock).
  Now: system-settings R23: the dock's tiles include System Settings', and
  the window is over `desktop.background`, with no card.
- **R64:** The README says `make run` shows the demo, and its layout section
  names `src/libraries/org.solibre.toolkit/`, `src/applications/org.solibre.demo/` and the
  folders of [Vendored libraries](#vendored-libraries).
  Now: desktop R63: the README says `make run` shows the desktop and how to
  launch the apps, and its layout section also names `src/services/org.solibre.desktop/`
  and `src/applications/org.solibre.files/`.
- **R65:** scene-workers' and display-core's smoke steps and references of
  boot 1 pass unchanged but for R68's edits.
  Now: desktop R70: they run with the desktop, which the startup file starts,
  and their references are taken again.
- **R66:** `src/libraries/org.solibre.toolkit/docs/`, `src/applications/org.solibre.demo/docs/` and
  `src/services/org.solibre.display/docs/` each hold `README.md`, `tutorial.md`,
  `how-to.md`, `reference.md` and `explanation.md`, as
  [Component docs](#component-docs) says, and `docs/README.md` links each,
  and this task's spec folder, as config-service R78 says.
- **R76:** `src/libraries/org.solibre.toolkit/docs/Doxyfile` has Doxygen build API
  pages from the toolkit's public headers into
  `build/docs/org.solibre.toolkit/html/`, never committed, by config-service
  R77's rules: it warns of every undocumented public declaration and fails
  on any warning, `make docs` runs it, and `scripts/check` runs it whenever
  a commit changes a toolkit public header or the `Doxyfile`.
  The toolkit's `reference.md` says `make docs` builds those pages.
- **R67:** gui.md's other sections hold: the toolkit adds no Wayland or X11
  path, no exceptions, and no new library in the core or the helpers.
- **R68:** Each earlier spec requirement or section this task changes gains
  a `Now: toolkit-demo R<n>` line and a change log row naming this spec's
  requirement:
  - scene-workers R1, R6, R10, R20, R25, R28, R29, R31, R38, R42, R44,
    R47 (its re-created window keeping its size, R47 here), R49, R50, R57, R59, R62, R63, R66, Q3, its Out of scope, Assumptions
    (resizing), Interfaces and messages, Scene nodes, Tree rules, Tokens,
    Limits, Decorations, Damage, Startup file, Window record and Messages;
  - seat-helper-split R9, R12, R14, R19, R26, R34 and Interfaces and
    messages;
  - display-core R16, R42, R43, its Out of scope, Theme file, The scene
    (its cursor), Damage, Frame times, and Smoke test (its introduction
    and second boot's row);
  - console-shell's Edition layout and Smoke test, as gui-toolchain R45
    extended them.

### Testing

- **R69:** Native tests cover the layout (R11 to R15) against
  CSS-flexbox cases, offsets in both forms ([Scene nodes](#scene-nodes)),
  among them a percentage offset's animation across a resize with no
  commit and `ProgressBar`'s bar ending each run with its right edge on
  the track's at both sizes, the text (R16 to R19) through the worker's
  calls against Unicode's `LineBreakTest.txt` at 15.0.0,
  `GraphemeBreakTest.txt` and `WordBreakTest.txt` at 15.1.0, as libunibreak's
  archive holds them, and
  `BidiCharacterTest.txt` at 17.0.0, as SheenBidi's does, every case
  agreeing but those libunibreak's own test skips (for line breaks, 34
  cases of LB25's regex tailoring in Example 7 and 1 of XX treated as AL),
  each named in the test with its reason, the states, focus, editing, scrolling, scroll bars, lists,
  animations and not-responding logic (R20 to R49, R72 to R75) against a
  fake clock and fake core and app, the core's resizing, scroll routing, key repeat and cursors (R36,
  R37, R47, R48, R50) against fake workers, the toolkit (R51 to R57)
  against a fake worker, and the demo's state (R58).
- **R70:** The gate runs [Reference cases](#reference-cases) natively, each
  an offline match for its committed image; `make update-references`
  rewrites them and `tests/smoke/references/demo-boxes.txt`, which the
  `demo scale 2` case checks against its two layouts, as display-core's
  `scene light` checks `scene-boxes.txt`.
- **R71:** Boot 2 runs the rows of [Smoke test](#smoke-test) after
  `frame time at scale 2`, its references taken and compared as that
  section says.
  Now: desktop R70, Smoke test: the demo's window is opened by `dock launch`
  before `frame time at scale 2`, its references are taken again with the
  bar and the dock on screen, and `demo frozen` and `demo killed` gain the
  checks Smoke test says.
  Now: system-settings R34: `frame time at scale 2` starts System Settings,
  clicks its switch ten times and quits it by Super+Q, then clicks the demo's
  `Count`; boot 2's `settings` rows follow `worker frame times`.

## Interfaces

### App interface

Now: file-tracking R33, R39, R42: the field and area messages are the toolkit's, which edits and keeps its copy; the menu lists cross in `menu-items` batches.

`app`, version 2, `max-size` 16384 (Now: desktop R34, R42: version 3, with
the changes of desktop's App interface; files-app R39: version 6, with
`focus-field`, `clear-focus`, `scroll-to-row` and `field-focus`, and
`first-focus` on `set-field`; toolkit-showcase Q2: version 9, as
toolkit-parts' R14 says, with the messages of the split view, the divider
and the tooltip). Version 1's `session`, `join`,
`destroy-window`, `node-remove`, `commit`, `region`, `key`, `focus` and
`close` stay as they were. Lengths are logical units; strings UTF-8.

| Message | From | Fields |
| --- | --- | --- |
| `create-window` | app | version 1's, and `min-width`, `min-height` (64 to the window's size); `resizable` |
| `node-add` | app | version 1's, `kind` also `button`, `field`, `scroll`, `list`; `row`, 0 to 999,999, used only under a list; `before`, the child of the same parent the node is placed before, or 0 to place it last |
| `set-box`, `set-button`, `set-scroll`, `set-list`, `set-text`, `set-field`, `set-surface`, `set-region` | app | `window`, `node`, then the [Scene nodes](#scene-nodes) properties of that kind, replacing all of the node's |
| `set-transition` | app | `window`; `node`; `property` (`fill`, `border`, `colour`, `opacity`, `offset`); `duration` (a duration role or token, or 0 to 10,000 ms; 0 removes it); `easing` (`linear`, `ease-in`, `ease-out`, `ease-in-out`) |
| `animate` | app | `window`; `node`; `property`; `from`, `to` (strings of at most 64 bytes, of the property's kind); `duration`; `easing`; `repeat` (0 to 1,000); `alternate` |
| `stop-animation` | app | `window`; `node`; `property` |
| `pong` | app | `serial` |
| `edited` | worker | `window`; `node`; `serial`; `text`, at most 1,024 bytes |
| `submitted` | worker | `window`; `node` |
| `rows-wanted` | worker | `window`; `node`; `first`, `last` |
| `resized` | worker | `window`; `width`, `height` |
| `ping` | worker | `serial` |

Now: toolkit-parts R51 (App interface): `set-field` and `set-text-area` also
have `joins-undo`, a bool, false by default; see Scene nodes.

`region` now also comes from buttons. `property` `offset` covers
`offset-x` and `offset-y` together. `from` and `to` are, for `fill`,
`border` and `colour`, a colour resolved as [Tokens](#tokens) says; for
`opacity`, a decimal from 0 to 255; for `offset`, two offsets
([Scene nodes](#scene-nodes)), x then y, with one space between. Another
`from` or `to` is a protocol error.

### Worker interface

`worker`, version 2 (Now: desktop R34, R42: version 3; `start` also
carries `desktop` and `bundle`, `window` also `kind`, `x` and `y`, and
the core sends `screen`). Version 1's messages stay, with these changes:

| Message | From | Fields |
| --- | --- | --- |
| `window` | worker | version 1's, and `min-width`, `min-height`, `resizable` |
| `key` | core | version 1's, and `repeat` |
| `scroll` | core | `window`; `source` (`wheel`, `finger`, `continuous`); `dx`, `dy` (wheel: 1/120 notches; others: points, libinput's amount taken as logical units, rounded to the nearest point and kept within the field's range); `stop` (finger lifted) |
| `resize` | core | `window`; `width`, `height` |
| `resized` | worker | `window`; `width`, `height`, the size of the `buffer`s and `frame`s that follow |
| `cursor` | worker | `window`; `shape` (`arrow`, `text`) |
| `not-responding`, `responding` | worker | none |
| `frame` | worker | version 1's, and `draw-time`, the microseconds (0 to 10,000,000) from the start of its layout to its send |

Now: toolkit-parts R74 (Worker interface, `cursor` `shape`): also `pointer`,
which the worker asks for while the pointer is over an enabled `link`.

Now: canvas-slider R6, R22 (Worker interface, `scroll`): also `modifiers`, the
bits `key` uses; `worker` is version 13.

### Process interface

`processes`, version 2. Version 1's messages stay as they were, except
`start-app`: its `title` is 0 to 64 bytes, and it gains `program`
(`test-client`, `demo`) (R6).

Now: desktop R10 to R12: version 3, which replaces `start-app` by
`start-test-client` and adds `start-bundle` and `start-desktop`.

### Scene nodes

Now: toolkit-showcase R25: a pop-up menu's item with `checked` set has its
title after a 16-unit column holding `✓`, and a menu with no checked item
has no column.

Every kind has the **common** properties: `role` and `label` (as version
1), `opacity` (0 to 255, applied to its own drawing and its children's),
`offset-x` and `offset-y` (each an **offset**, moving it and its children
after layout, not moving others), and the item properties of
[Layout properties](#layout-properties). A **container** is a `box`,
`button`, `scroll` or `list`: it has `fill`, `border`, `border-width`,
`radius` and `clip` as version 1's box, and padding.

| Kind | Properties | Children |
| --- | --- | --- |
| `box` | container; `direction`, `justify`, `align`, `gap` | any |
| `button` | a `box`'s; `enabled` | any but controls |
| `scroll` | container | exactly one, its content, laid out at the scroll's width and its content height; clipped |
| `list` | container; `rows` (0 to 1,000,000); `row-height` (1 to 1,024) | rows, each laid out at the list's width and `row-height`; clipped |
| `text` | `text` (at most 4,096 bytes); `font`; `colour`; `align` (`start`, `centre`, `end`); `wrap` (`none`, `words`); `max-lines` (0 to 1,000); `overflow` (`clip`, `ellipsis`) | none |
| `field` | container less `clip` (always clipped); `text` (at most 1,024 bytes); `placeholder` (at most 256 bytes, drawn in `field.placeholder` while empty); `font`; `colour`; `max-length` (1 to 1,024 code points); `enabled`; `seen` (R35; Now: file-tracking R39: gone, the toolkit edits the field and no set carries a serial) | none |
| `surface`, `region` | version 1's | none |

Now: text-editor (Scene nodes): also `text-area`: container less `clip`
(always clipped); `font`; `colour`; `enabled`; no children; its text set
only by `set-area-text`.

Now: system-settings R11 (Scene nodes): also `switch`: the common properties;
`on`; `enabled`; an `auto` width or height is 40 or 24 units; no children;
a control, whose parent rules are a `field`'s (`seen` is the app's `set-switch`'s).
Now: controls-state-in-app-part-1 R1 (Scene nodes, `switch`): there is no
`seen`; the node is drawn only, on or off as the app last set it.

Now: canvas-slider R5, R10, R17 (Scene nodes, `box`): a `box` also has
`pointer-buttons` (left 1, right 2, middle 4; 0 takes none), `keep-drags`
(`newest` or `every`: which of its drags are kept while the app can't take
messages), `focusable` (it is a control) and `takes-ring` (it draws the focus
ring of the control it is in).

Now: canvas-slider R20, R23 (Scene nodes, `scroll`): a `scroll` also has
`axes` (`vertical` or `both`) and `keep-center`. With `both`, its content is
laid out at its own width and height, and at least at the scroll's on each
axis.

Now: spreadsheet R13, R34 (Scene nodes): also `grid`: container less `clip`
(always clipped); `rows`, `columns`; `enabled`; its selection; `bar`, a
`field` node of its window or none; its open edit's `field` node or none; no
children; a control, whose parent rules are a `field`'s.

Now: grid-cell-editor R1, R16 (Scene nodes): a `grid`'s `bar` is renamed
`linked-field`, and its open edit's `field` node is the cell editor the toolkit
makes as the grid's one child.

Now: toolkit-parts R70 (Scene nodes): a `box` also has `hidden`: a hidden box
and everything in it has no box, draws nothing, takes no press and no focus,
and a focused control in it loses focus (`field-focus` false); its nodes, and
a field's text, caret and history, stay.

Now: toolkit-parts R51 (Scene nodes): a `field` and a `text-area` also have
`joins-undo`: when true the worker keeps the field's text history for the app's
undo stack, reports each step (`text-step`) and answers `undo-text`; the toolkit
sets it only while the field's window has a stack and the app hasn't kept the
field out, and it is false otherwise.

An offset is a decimal from −8192 to 8192 in units, or `<p>%`, `p` a
decimal from −100 to 100, that share of the parent's box less its padding
(for node 0, the content box): its width for `offset-x`, its height for
`offset-y`. Another value is a protocol error. The worker resolves a
percentage to units at each layout (R11), resizes included, so it follows
the parent's size without the app; the resolved units are then drawn as
R14 says. A transition (R43) or animation (R44) of `offset` resolves both
its ends from the latest layout (R11) at each frame and moves between those units (R45), so
its ends may mix the two forms.

Every hit test (hover, presses, R50's cursor, R38's scroll target and
R73's band) uses each node's box as last drawn, with its offset and any
motion of it, and only where it is drawn, its ancestors' clips applied.

### Layout properties

| Property | On | Values | CSS |
| --- | --- | --- | --- |
| `direction` | box | `none`, `row`, `column` | `flex-direction`, `none` being R12's |
| `justify` | box | `start`, `centre`, `end`, `space-between` | `justify-content` |
| `align` | box | `start`, `centre`, `end`, `stretch` | `align-items` |
| `gap` | box | a spacing role or token, or 0 to 1,000 | `gap` |
| `padding-top`, `-right`, `-bottom`, `-left` | containers, field | as `gap` | `padding` |
| `x`, `y` | items under `none` | 0 to 8192 | — |
| `width`, `height` | items | `auto` or 0 to 8192 | `flex-basis` and the cross size; `auto` is the content size (R13) |
| `min-width`, `min-height`, `max-width`, `max-height` | items | 0 to 8192; `max-` also `none` | as named; `min-` defaults to 0, not `auto` |
| `grow`, `shrink` | items | 0 to 1,000 | `flex-grow`, `flex-shrink`; defaults 0 and 1 |
| `align-self` | items | `auto`, `start`, `centre`, `end`, `stretch` | `align-self` |

Borders take no layout space: a border is drawn inside its box.

Now: canvas-slider R24 (size limits): `x`, `y`, `width`, `height`, the
minimums and the maximums go to 32,768, where they went to 8192.

Now: canvas-slider R15 (Layout properties, `grow`): on the wire `grow` goes to
65,535, which a slider's parts use to share its track; the public `SetGrow`
still takes 0 to 1,000.

### Tree rules

scene-workers' [Tree rules](../scene-workers/spec.md#tree-rules) gain:

| Change | Breaks the rule when |
| --- | --- |
| `node-add` | its parent is a `text`, `field`, `text-area`, `surface` or `region`; a control under a `button`; a second child under a `scroll`; under a list, a `row` not below its `rows` or held by another child, or a `before` other than 0; elsewhere, a `before` other than 0 that isn't a child of its parent |
| A `set-` | a `max-` below its `min-`; a list's `rows` dropping below a child's `row`; a field's `text` of more than its `max-length` code points, when its `seen` is the field's latest serial (R35) |
| `set-transition`, `animate`, `stop-animation` | its window or node isn't in use |

Now: text-editor (Tree rules): a `text-area`'s parent rules are a `field`'s.

Now: spreadsheet R13 (Tree rules): a `grid`'s parent rules are a `field`'s,
and a window holds one `grid`.

Now: grid-cell-editor R1 (Tree rules): a `grid` may hold one `field` child, its
cell editor; any other child still breaks the rule.

Now: canvas-slider R11, R19 (Tree rules): a `box` that takes pointer buttons
or is `focusable`, as a pointer area's and a slider's are, breaks the rule
under a `button`, as a control does.

Now: canvas-slider R26 (Tree rules): a `set-surface` may leave its pixels out
only when the node already holds pixels of the same size.

`set-transition`, `animate` and `stop-animation` are changes of the
pending copy, as `set-` messages are: each counts in scene-workers' changes
before a commit, and takes effect at the commit.

### Limits

scene-workers' [Limits](../scene-workers/spec.md#limits) gain:

| Limit | Value |
| --- | --- |
| Transitions and running animations per window | 256 |
| Text bytes in one window's committed tree | 256 KiB |
| Pending `edited`, `rows-wanted`, `resized` and `ping` kept by a worker | one per field, list and window, and one `ping` (R34, R42, R47, R48); a grid's events, up to 4,096 in order, and one `cells-set` or `cells-refused` per grid (Now: spreadsheet R34). Now: file-tracking R46: no `edited` is pending any more (the toolkit edits); the worker keeps a busy app's `key`, `text-pointer`, `text-focus` and `grid-pointer` input in order up to 1,024, the newest `text-viewport` per node, and the rest as before |
| A `resize` outstanding to a worker | one (R47) |
| A `resized` | only answering the outstanding `resize`, at its size |
| A `cursor` | naming one of the worker's windows that has had `window` and isn't gone |
| A `pong` | its serial the outstanding ping's (R48). Now: steadier-speed-checks R19, R21: or the oldest settle ping's |
| Text areas | 4 per window; a text area's text is not counted in the 256 KiB of a window's text (Now: text-editor, Limits) |
| Grids | 1 per window (Now: spreadsheet, Limits); a grid's shown texts are not counted in the 256 KiB of a window's text; a cell's shown text is 256 bytes, a `set-cells` 256 cells and 8,192 bytes of text; grid events kept for an app 4,096 |
| A window's buffers after `resized` | at most 2 of its new size, each checked as scene-workers' row says; the old-size ones the core still holds don't count towards the 2, are released by the core once it shows a frame of the new size, and may then be closed; all of them are closed when the window goes |

Now: canvas-slider R3, R10 (Limits, input kept by a worker): a slider's
presses, releases, drags (those in a row kept as the newest alone) and keys,
and a pointer area's presses and releases, count in the 1,024. A pointer
area's drags are counted apart, up to 1,024, a further one replacing the
newest kept of its press, or dropped when none of its press is kept. The
release of a press sent or kept, or the message that ends it without one, is
always kept, even past the 1,024; a dropped press's drags and release are
dropped too.

Now: controls-state-in-app-part-1 R8, R17 (Limits, input kept by a worker): a
click on a switch, a checkbox or a radio option, and a divider's presses,
drags (those in a row kept as the newest alone) and releases, count in the
1,024 too.

### Field keys

Now: text-editor R42: replaced by Text keys, which use Super and Alt in
place of Ctrl.

Ctrl is either Control key. Each moves the caret, or, with a selection and
no Shift, collapses it to the selection's start (backward moves) or end.
Word moves and deletions pass over the segments that aren't words.

| Key | Moves, or deletes, |
| --- | --- |
| Left, Right | one grapheme back, forward |
| Ctrl+Left, Ctrl+Right | to the start of this or the previous word, the end of this or the next |
| Home, End | to the start, the end |
| BackSpace, Delete | deletes the selection, else one grapheme back, forward |
| Ctrl+BackSpace, Ctrl+Delete | deletes the selection, else to the word start back, the word end forward |
| Ctrl+A | selects the whole text |

### Accessibility roles

`window` (node 0), `group` (box, scroll), `button`, `text-field`, `label`
(text), `list`, `list-item` (a list's rows), `image` (surface),
`progress`. The toolkit gives each widget its role and, as its label, its
text, or for a field its placeholder.

Now: desktop R67: also `menu-bar`, `menu`, `menu-item` and `toolbar`.

Now: text-editor (Accessibility roles): also `text-area`.
Now: system-settings R14: also `switch`.
Now: toolkit-parts R72: also `link`.

Now: spreadsheet R35: also `grid`.

Now: canvas-slider R4, R19 (Accessibility roles): also `slider`; a pointer
area's role is `group`.

Now: toolkit-showcase (Accessibility roles): also `checkbox`, `radio-group`,
`radio`, `select`, `separator` and `heading`, and a widget's tooltip is its
accessible description.

Now: toolkit-polish R18, R50: also `menu-item-checkbox` (a checkable menu
item, with its checked state), and a control's label is its linked labels'
texts, joined by one space, unless `SetLabel` gives one.

Now: basic-widgets R18, R29, R34 (Accessibility roles): a collapsible
section's header is named `Collapse <title>` or `Expand <title>`, a number
field's buttons `Increase` and `Decrease`, and an input dialog's field the
dialog's text.

### Tokens

scene-workers' [Tokens](../scene-workers/spec.md#tokens) order, after
R20's choice of role, also resolves spacings (`gap`, padding) and
durations (`duration`): its step 3 takes a decimal from 0 to 1,000 for a
spacing and from 0 to 10,000 ms for a duration, and its step 4 gives 0.

### Theme additions

Tokens and roles are added to `themes/solibre.kdl`; a role now names a
duration token too. Every role in the table below must appear, as the
scene's roles must (`missing role`, reported after scene-workers' in the
table's order); other state roles (R20) may. A new node
`fallback bundle="<bundle id>" file="<name>"`, as `font`'s rules, may
appear up to 7 times; an eighth, one naming the bundle and file of an
earlier one, or one whose file would make a ninth distinct file, prints
`malformed node` with `<where>` `node <n>`. Its files
count towards the 8 distinct font files (scene-workers R59), and the core
sends them after the tokens' (scene-workers R28). The shipped theme falls
back through Noto Sans, then Noto Sans Arabic, Hebrew, Devanagari and Thai,
then Noto Color Emoji.

| Kind | New roles |
| --- | --- |
| Colour | `focus.ring`, `button.fill.disabled`, `button.text.disabled`, `field.border.focus`, `field.fill.disabled`, `field.caret`, `field.selection`, `field.placeholder`, `scroll.indicator`, `scroll.bar.track`, `scroll.bar.thumb`, `scroll.bar.thumb.hover`, `scroll.bar.thumb.pressed`, `list.row.fill`, `list.row.placeholder`, `progress.track`, `progress.bar` |
| Spacing | `scroll.bar.width` (a new `bar`, 12) |
| Duration | `motion.state` (`quick`, 120 ms), `motion.scroll` (a new `scroll`, 160 ms), `motion.fade` (a new `fade`, 200 ms), `motion.progress` (a new `progress`, 1,200 ms) |

Now: desktop R59: the desktop's Theme additions, 24 colour roles and two fonts,
must appear too, reported after these in their own table's order.

Now: spreadsheet R35: the grid's seven colour roles (`grid.fill`,
`grid.fill.disabled`, `grid.line`, `grid.header.fill`, `grid.header.text`,
`grid.header.selected`, `grid.selection`) must appear too, reported last.

Now: toolkit-parts R28, R38, R72: seven colour roles (`separator`,
`button.destructive.fill`, `button.destructive.fill.hover`,
`button.destructive.fill.pressed`, `button.destructive.text`, `link.text`,
`link.visited`) must appear too, reported last. The shipped theme gives them
the tokens `line`, `danger`, `danger-hover`, `danger-press`, `on-accent`,
`link` and `link-visited` (`danger-hover` and `danger-press` are `danger` mixed
10% with white and with black).

Now: toolkit-showcase R45, Stock widgets: nine more color roles
(`choice.fill`, `choice.fill.disabled`, `choice.border`, `choice.fill.on`,
`choice.fill.on.hover`, `choice.fill.on.pressed`, `choice.fill.on.disabled`,
`choice.mark`, `choice.mark.disabled`) and the font role `font.heading` must
appear too, reported last; `focus.ring` and `field.border.focus` take the new
token `focus`, and `choice.fill.disabled` the new token `clear`.

Now: canvas-slider R19 (Theme additions): the slider's color roles
(`slider.track`, `slider.fill`, `slider.knob`, `slider.knob.border` and their
state roles, as that requirement's table names them) must appear too, reported
last.

Now: slider-follow-ups R14 (Theme additions): the tick marks' roles
(`slider.tick`, `slider.tick.medium`, `slider.tick.faint` and their
`.disabled` ones) must appear too, reported last.

### Decorations

scene-workers' [Decorations](../scene-workers/spec.md#decorations) gain:

| Part | Box | Drawn with |
| --- | --- | --- |
| Resize area | a resizable window's band 5 units wide outside its border; within 12 units of a corner along an edge, that corner's. It takes the pointer before any window below it and after any window above it | nothing; [Cursors](#cursors) |
| Not-responding mark | the title bar, and the title, which reads `<title> (not responding)`, clipped as ever | `window.title.fill.unresponsive`; no overlay, so the content stays live |

Damage gains: a resize damages the frame before and after; the mark, the
title bar.

### Cursors

Now: toolkit-parts R74 (Cursors): also the pointing hand, a smooth curved
shape in `cursor.fill` with a `cursor.border`, over an enabled link.

Drawn as the arrow is, `cursor.fill` with a 1-unit `cursor.border`,
centred on the hotspot: the horizontal, vertical and two diagonal
two-headed arrows (16 units long, heads 6 wide) for the edges and corners,
and the I-beam (12 high, serifs 5 wide). Each shape's bounds are its
outline grown by its border. Damage gains: a change of shape damages the
old shape's bounds and the new one's.

### Window record

`state` is also `not-responding` (R48); `unresponsive` takes precedence.

### Frame times

`core/frame-times` gains two lines, over every worker's `draw-time`, a
`frame` being full when its damage covers more than half its buffer, as
the core counts it:

```text
worker-partial <count> <p50> <p95> <max>
worker-full <count> <p50> <p95> <max>
```

### Toolkit API

Namespace `solibre::toolkit`. Errors are `std::expected<T, Error>`, `Error`
naming the rule broken. Widgets are owned by their parent through
`std::unique_ptr`; adding returns a reference. Every setter takes effect
at the next commit (R52).

| Class | Calls |
| --- | --- |
| `Application` | `Connect()`; `Run()`; `LastFailure()` (why `Run` gave 1: empty when the connection ended in order); `Quit(code)`; `Post(function)`; `After(milliseconds, function)` (Now: toolkit-parts R17: `Watch(descriptor, on_readable)`; R10, R11: `CreateWindow(title, size, options)` takes `WindowOptions` (title-bar buttons, resizable, minimum size) in place of the minimum size and `resizable`; `CreatePanelWindow(owner, title, size, options)`) |
| `Window` | made from an application, title, size, minimum size and `resizable`; `SetContent`; `Close`; `OnClose(→ bool)`, `OnResized` (Now: desktop R67: also `SetTitle`, `OnKey`, `OnFocused`; files-app R43: `ClearFocus`; toolkit-parts R3: `OnKey`'s `Key` carries the held `Modifiers`) |
| `Widget` (every widget) | the item properties of [Layout properties](#layout-properties); `SetOpacity`; `SetOffset` (each axis in units or a percentage, as an offset is); `SetTransition`; `Animate`; `StopAnimation`; `SetLabel` |
| `Column`, `Row`, `Box` | `Add`, `Insert`, `Remove` (Now: toolkit-parts R37: gives `std::expected<std::unique_ptr<W>, Error>`, `kOutOfRange` for a widget that is not its child, in place of null), `Clear`; `SetGap`, `SetPadding`, `SetJustify`, `SetAlign`; `SetFill`, `SetBorder`, `SetRadius`, `SetClip` |
| `Label` | (Now: toolkit-parts R18, R36: `Label::Body(text, color)` and `Label::Styled(text, font, color)` give a `std::expected<std::unique_ptr<Label>, Error>`) `SetText`, `SetFont`, `SetColour`, `SetAlign`, `SetWrap`, `SetMaxLines`, `SetOverflow` |
| Helpers | Now: toolkit-parts R36, R37: `Ignore(result)` (an `expected` of any value, or a `bool`), `FirstError(results...)` (a `std::optional<Error>`, none when all succeeded), `All({steps})`, `AddTo(parent, child)` (`Add` as a call), `Metric::Units(n)`, `SetCardContent(window)` and `AddButtonRow(card)` of `card_layout.h`. The optionals audit of every public call (R37): changed to optionals: `Container::Remove`, `DocumentController::Start` (an `expected`), `Application::BundleFolder`, `Environment::bundle`, `FoundAppInfo::icon`, `MenuItemInfo::title`; checked and kept, each for its reason: `MenuItem::SetShortcut` (empty clears, a setter's text), `UndoStack::UndoTitle` and `RedoTitle` (empty is the name of an unnamed step, R50), `Duration::role` and `Metric::role` (a role or the other member, the type's own alternative), `OwnedFd::Get` (-1 is the handle's closed value, as a descriptor is), `FallibleVector::Data` (the port's own, never an app's), `Widget::ReplaceContent`'s `old_child` (detail); the dialogs' `owner` and `ChooserAnswers` change with R38 to R41 |
| `Button` | made with its text; `SetText`, `SetEnabled`; `OnClicked` (Now: desktop R67: also `SetContent`, `SetFill`, `SetRadius`, `SetPadding`, `OnHovered`; desktop R73: `OnClicked` also takes a handler given the click count; toolkit-parts R4: the handler is given a `Click`, the count and the held `Modifiers`, in place of the count) |
| `TextField` | `SetText`, `Text`, `SetPlaceholder`, `SetMaxLength`, `SetEnabled`; `OnEdited(text) → optional amended text`; `OnSubmitted` |
| `ScrollView` | `SetContent` |
| `List` | (Now: toolkit-parts R6 to R8: `SetSelected`, `Selected`, `OnSelected`, `SetKeysEnabled`, `SetTypeAhead`) `SetRowCount`, `SetRowHeight`, `SetRowBuilder(index → widget)`; the builder runs for each wanted row, and rows outside the wanted range are dropped; `SetRowCount(n)` first drops every row held at or past `n`, in the same transaction, so a list shrinks whenever the turn has room for the removals of the rows it drops and its own change; when it has not, `SetRowCount` gives `Error::kTooManyChanges` and drops no row (R52) |
| `ProgressBar` | (Now: basic-widgets R5 to R10: it has an optional value, which it fills the track to, ending the animation, and a percentage label the app turns on; without a value it looks as here, the track being a child of a row of role `progress`) indeterminate: a track, a box of fill `progress.track`, `direction` `row`, `align` `stretch` and no padding, holding a `progress.bar` box of `width` 0 and `grow` 3 and an empty box of `width` 0 and `grow` 7, so the bar is as high as the track and 30% of its width; the bar's `offset` animated (R44) from `0% 0` to `70% 0`, its right edge then meeting the track's, each way over `motion.progress`, `ease-in-out`, `repeat` 0 and `alternate` |
| `Image` | `SetPixels` (Now: desktop R41, R51: with an `Alpha` mode, and `SetIcon(folder, name, size)`, R37, R42) |

An application connects once: a second `Connect` returns an error and
changes nothing. On `close`, the toolkit calls the window's `OnClose`; with no handler, or
when it returns true, it destroys the window in that event's transaction,
and when it returns false the window stays. `Column` and `Row` are boxes
of `direction` `column` and `row`; `Box` is one of `direction` `none`, its
children placed by their `x` and `y`.

Default looks: `Button` a button with `button.fill`, `button.radius`,
padding 8 and 16, its text `font.body` in `button.text`, centred; `TextField`
a field 36 high with `field.fill`, a 1-unit `field.border`, `field.radius`,
padding 8, `font.body`, `text.body`; `Label` `font.body`, `text.body`;
`List` places each widget its builder returns in a row box, the list's
child for that row: a `box` of role `list-item`, `direction` `row`,
`align` `centre`, fill `list.row.fill`, `padding-left` and
`padding-right` 8. A window's content fills the window's content box: the
window's root is a `column` with `align` `stretch`, and `SetContent` gives
the content `grow` 1, which the app may change.

### Demo window

Now: toolkit-showcase Demo window (R28 to R33): the window is 900 × 640
units, a split view of a stack sidebar and eight pages; what follows is
replaced.

Now: desktop R57: titled `Toolkit Demo`.

Now: toolkit-parts R62, R57 (Demo window): the root is a tab view, with no
padding, of `Basics`, the column below, and `Parts`, which shows the parts
every app shares and opens a panel window, a dialog and a window with the
title-bar options; `Count` registers an undo step and the Edit menu holds
Undo and Redo.

Titled `Demo`, 560 × 640 units, minimum 360 × 480, resizable. The root is a
column with padding `card.padding`, gap `card.gap`, fill `card.fill`:

| Part | Content |
| --- | --- |
| Heading | `Toolkit demo`, `font.title`, `text.title` |
| Paragraph | wrapping `text.secondary`: `This window is laid out, drawn and animated by its scene worker, so it keeps working when the app is busy. Resize it to see this text reflow. Hebrew שלום and Arabic مرحبا read right to left.` |
| Field | a `TextField`, placeholder `Type something`, stretched |
| Echo | `You typed: <the field's text>`, `text.secondary`, one line with an ellipsis |
| Digits | a `TextField`, placeholder `Digits only`, 160 wide |
| Buttons | a row, gap `card.gap`, its children `shrink` 0: `Count`, then the label `Clicks: <n>`, then a disabled `Disabled` |
| Freeze | a row, its child `shrink` 0, holding the button `Freeze for 10 seconds` |
| Progress | a `ProgressBar`, stretched, 6 high |
| List | a `List`, growing to the rest, 1,000 rows of 28 units, row `i` the label `Row <i + 1>` in its row box |

### Edition layout

Owned by uid and gid 0:

```text
applications/                                                dir 0755
applications/demo.app/                                       dir 0755
applications/demo.app/demo                                   file 0755
applications/demo.app/manifest.kdl                           file 0644
libraries/org.solibre.toolkit/                               dir 0755
libraries/org.solibre.toolkit/0/                             dir 0755
libraries/org.solibre.toolkit/0/libsolibre-toolkit.so.0      file 0755
libraries/org.solibre.toolkit/0/manifest.kdl                 file 0644
libraries/<bundle>/                                          dir 0755, each row of Vendored libraries
libraries/<bundle>/<abi>/                                    dir 0755
libraries/<bundle>/<abi>/<library>                           file 0755
libraries/<bundle>/<abi>/<each licence file>                 file 0644
libraries/<bundle>/<abi>/manifest.kdl                        file 0644
```

Now: desktop R60: `applications/demo.app/icons/` holds `demo-1x.pam` and
`demo-2x.pam`, and the image gains Files' bundle and the desktop's.

### Vendored libraries

As gui-toolchain's [Vendored sources](../gui-toolchain/spec.md#vendored-sources)
and [Library bundles](../gui-toolchain/spec.md#library-bundles) rows,
pinned at the releases the table names. Each links only musl.

| Folder and bundle | Name | Archive | ABI | Library | Licence files |
| --- | --- | --- | --- | --- | --- |
| `vendor/libraries/io.github.adah1972.libunibreak`, `io.github.adah1972.libunibreak` | `libunibreak` | `libunibreak-6.1.tar.gz`, libunibreak's GitHub release | 6 | `libunibreak.so.6` | `LICENCE` |
| `vendor/libraries/io.github.tehreer.sheenbidi`, `io.github.tehreer.sheenbidi` | `sheenbidi` | `v3.0.0.tar.gz`, GitHub's generated `archive/refs/tags/` tarball | 3 | `libSheenBidi.so.3` | `LICENSE` |

### Messages

| Program | Text | Then |
| --- | --- | --- |
| core | `display-core: app of worker <pid> is not responding` | R48 |
| core | `display-core: app of worker <pid> is responding` | the mark goes |
| core | `display-core: cannot start the demo: <strerror>` (Now: desktop R13: `display-core: cannot start <app id>: <strerror>`) | carries on |
| demo | `demo: cannot connect to the display` | exit 1 |
| demo | `demo: cannot make the window` | exit 1 |
| demo | `demo: <cause>` (`LastFailure`: `the display's version is not one the toolkit speaks`, `cannot receive: errno <n>`, `bad message: <problem>`, `cannot send: errno <n>`, `cannot encode a message: <problem>`) | exit 1, after `Run` |

Now: adoption R2: two more lines. `demo: cannot reach the pinned-places service; keeping the pinned folders in memory` is said once in the app's life and it carries on (pinned-folders R32), and `demo: cannot watch the pinned-places config` is said when the loop refuses the watch, and it carries on (config R10).

A problem that quotes text the app sent (a role, a font or a colour name, a field's text) writes that text's control and C1 bytes as gui-toolchain's `\xNN`, so no problem line holds a terminal escape.

### Component docs

Each page is for its readers: the toolkit's for app authors (a tutorial
that builds a window with a button and a field; how-to guides for lists,
animation, amending edits and keeping work off the event loop; the
reference of every class and call; the explanation of server-side
behaviours, commits, sessions, not responding, and why widgets are
retained objects with stable identity, a declarative layer to come); the
demo's for anyone
running it (what each part shows and how to try the freeze); the display
bundle's for theme and toolkit authors (the theme file and its roles, the
startup file, the `app` interface's messages and limits, and why the
server draws everything). Each `README.md` says what its bundle is and who
each page is for, and links the other four, this spec, the design and
`docs/README.md`, as config-service R70's does.

### Reference cases

As scene-workers', at scale 1 unless the row says.

| Case | Draws |
| --- | --- |
| `layout` | 640 × 400: rows and columns of fixed and growing boxes with each `justify`, `align`, gap and padding |
| `text wrap` | 480 × 320: the demo's paragraph at widths 400, 240 and 120, and with `max-lines` 2 and an ellipsis |
| `text scripts` | 480 × 200: Latin, Greek, Cyrillic, Arabic, Hebrew, Devanagari and Thai lines, and a right-to-left paragraph aligned `start` |
| `controls` | 480 × 320: a button normal, hovered, pressed, disabled and focused; a field empty, focused with its caret, with a selection, scrolled sideways and disabled |
| `list` | 320 × 320: a list scrolled to row 40 of 100 with rows 45 to 47 missing, and its indicator |
| `scroll bar` | 480 × 320: three lists of 100 rows scrolled to row 40, each with its bar shown, the thumb normal, hovered and pressed |
| `animation` | 320 × 120: a transition at 0, 50% and 100% of its duration on a fake clock |
| `decorations 2` | 640 × 400: a not-responding window and each resize cursor |
| `demo light`, `demo dark` | the demo's window, 560 × 640 |
| `demo narrow` | the demo's window resized to 360 × 480 |
| `demo scale 2` | the demo's window at scale 2; it also writes `demo-boxes.txt` from its layouts at 560 × 640 and 360 × 540 ([Smoke test](#smoke-test)) |

Now: toolkit-parts R62, R64 (Reference cases): `demo light`, `demo dark`,
`demo narrow` and `demo scale 2` are retaken with the tab strip, `Basics`
selected, and `demo-boxes.txt` is rewritten from it; `parts`, `parts narrow`,
`pop-up menu`, `about window`, `destructive dialog` and `empty trash` are new.

Now: toolkit-showcase R43 (Reference cases): `demo light` goes; `demo dark`,
`demo narrow` and `demo scale 2` are retaken from the Text page at 900 × 640
(`demo narrow` at 360 × 480, hidden, with the menu button); `demo-boxes.txt`
is written by its own program, `test_demo_boxes`, from the pages and the
sidebar at 900 × 640 and at the 800 × 540 that `demo resize` leaves, in
`<name> <x> <y> <width> <height>` lines, each name starting with its page
(`text-`, `controls-`, `collections-`, `windows-`, `behavior-`) or `row-`
for the sidebar; and the demo's new cases of toolkit-showcase's Reference
cases are drawn by `test_demo_references`.

Now: canvas-slider R35 (Reference cases): `demo-boxes.txt` also holds the
Icons & images page's boxes, whose names start `icons-`.

### Smoke test

Now: canvas-slider R35 (Smoke test): two rows run just before `hung quit`,
`demo slider` and `demo pointer area`.

Now: toolkit-showcase R44 (Smoke test): every demo row acts on its widget
on the page that holds it, first clicking that page's row in the sidebar
when another page is shown (`demo shown` shows Behavior, `demo typing` the
Text page, `demo bar drag`, `demo bar page` and `demo scroll` the
Collections page, `demo animates` the Controls page at its Progress bar
section); `demo resize` leaves the window 800 × 540 units; `demo frozen`
stops the demo on Behavior for `frozen-pressed` and `frozen-marked`, then,
after continuing it, on Text for `frozen-typed` and on Collections for
`frozen-scrolled`; three rows follow `demo undo`: `demo sidebar`, `demo
search` and `demo overlay`. The demo's references are retaken, with
`demo-boxes.txt`.

Now: toolkit-parts R65 (Smoke test): the demo's references are retaken below
the tab strip, and four rows follow `app about`: `demo parts`, `dialog above`,
`panel hides` and `demo undo`.

Boot 2's rows, after `frame time at scale 2`, which now clicks the demo's
`Count` button where it clicked the window on top, and checks the record's
title `Demo` where it checked `Solibre` (Now: system-settings R34: it first
starts System Settings, clicks its switch ten times and quits it by Super+Q;
five `settings` rows follow `worker frame times`). Boxes come from
`tests/smoke/references/demo-boxes.txt`, whose lines are each
`<name> <x> <y> <width> <height>` in screen pixels, offset by the window's
place in the record: first `field`, `digits`, `count`, `progress`, `list`
and `list-thumb` (the list's thumb at offset 0), from the window laid out
at 560 × 640 units, then `resized-field`, `resized-digits`,
`resized-count`, `resized-freeze`, `resized-progress` and `resized-list`, from it laid out
at 360 × 540, the size `demo resize` leaves. The rows before `demo resize`
use the first set, and `demo resize`'s screendumps and every row after it
the `resized-` set; below, a name without the prefix means the box of the
set its row uses. Each reference
compares one region: the buttons row's (as wide as the field, grown 12 pixels)
for `demo-shown`, `demo-focus`, `demo-keyed`, `demo-clicked` and `frozen-pressed`; the field
to the digits field for `demo-typed` and `frozen-typed`; the list grown 12
pixels for the bar, scroll and `frozen-scrolled` references; the window with
its title bar and 12 pixels all round for `frozen-marked`, `demo-resumed` and
`killed-hover`; the window's content box for `demo-resized`; a row that names
its region uses that. References are at
2560 × 1600, scale 2. Since the progress bar never stops, boot 2's rows
leave the `progress` box out of every screen match, and
`UPDATE_REFERENCES=1 make smoke-test` (display-core R42) leaves it out of
its check that two screendumps are equal, `demo animates` excepted. With
`UPDATE_REFERENCES=1`, a row whose window has a focused field takes its
screendumps only once that field's caret has stopped blinking, shown
(R28), so each reference holds the caret shown.

Now: desktop Smoke test (the window's title is `Toolkit Demo`; `dock launch`
opens it before `frame time at scale 2`; `demo frozen` also clicks the bar's
`Toolkit Demo` title once `frozen-marked` is taken and passes on
`frozen-menu` within 5 seconds, then sends Escape; `demo killed` also passes
only when `core/apps` loses the demo within 5 seconds; the demo references
are taken again with the bar and the dock on screen).

| Label | Sends | Passes when |
| --- | --- | --- |
| `demo shown` | screendumps | `demo-shown` (count 10) within 30 seconds |
| `demo hover` | a move to `Count`'s centre | `demo-hover` within 5 seconds, in the buttons row's region (as wide as the field, grown 12 pixels) |
| `demo press` | a left press; then its release | `demo-pressed` in the buttons row's region; then `demo-clicked` (count 11) within 5 seconds |
| `demo keys` | Tab from the field, which took the focus (R23), twice, to `Count`; Space | the ring on `Count` in `demo-focus`, then count 12 in `demo-keyed`, within 5 seconds each |
| `demo typing` | a click in the field, the keys `Hello`, Left twice, `X`; then a click in the digits field and the keys `ab1` | `demo-typed` within 5 seconds: field `HelXlo`, echo `You typed: HelXlo`, digits `1` |
| `demo bar drag` | a move to `list-thumb`'s centre; a left press; 10 moves totalling 120 pixels down; a release | `demo-bar-hover` (bar shown, thumb hovered) within 5 seconds; `demo-bar-dragged` (thumb 120 pixels down, rows filled) within 5 seconds of the release |
| `demo bar page` | a click 60 pixels below the dragged thumb's bottom | `demo-bar-paged` (one page further) within 5 seconds |
| `demo scroll` | 10 wheel-down notches over the list | `demo-scrolled` within 5 seconds |
| `demo resize` | a press 2 pixels outside the frame's bottom-right corner, 10 moves to 400 by 200 pixels up and left, a release | `demo-resized` within 5 seconds, its paragraph on more lines; the record's size 400 by 200 smaller |
| `demo animates` | a settle, then the `Progress bar` child row's click; the record's input count showing its press and release, then a second settle; then screendumps 250 ms apart until three in a row match outside the `controls-progress` box (the page's scroll indicator, R40, has faded), those three being the first, second and third | not all three match in the `controls-progress` box, and all three match outside the `controls-progress` box; three in a row match outside it within 5 seconds of the second settle |
| `demo frozen` | `SIGSTOP` to the demo; a press on `Count`; its release; a click 4 pixels in from the field's right edge, then the keys `abc`; 10 wheel-down notches over the list | the record's `not-responding` while the press is held, within 8 seconds of the press, then `frozen-pressed`; `frozen-typed` (field `HelXloabc`, echo unchanged); `frozen-scrolled` (placeholder rows); then `frozen-marked`, the window with its title bar and a 12 pixel margin, taken last, after `frozen-scrolled`, while the demo is still stopped (only the record's `not-responding` is held to 8 seconds of the press) |
| `demo resumes` | `SIGCONT` to the demo | within 5 seconds the record's `ok` and `demo-resumed`: count 13, echo `You typed: HelXloabc`, rows filled |
| `demo freeze button` | a click on `freeze`'s centre, and nothing more | the record's `not-responding` within 8 seconds of the click, then `ok` within 15 seconds of it (R48, R53) |
| `demo killed` | `SIGKILL` to the demo; a move over `Count`; a click on the close button | the record's `unresponsive` within 5 seconds; `killed-hover`; the window gone and its worker ended within 5 seconds |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: Mull's 80% and the 80% gcovr branch floor over the
  new and changed C++ (the toolkit, the demo and the worker's and core's
  new code), every C++ test program run under AddressSanitizer and
  UndefinedBehaviorSanitizer but scene-workers Q1's one exception.
- **Q2:** The audit's harness for each generated decoder covers version 2 of
  `app`, `worker` and `processes`, from seeds `make update-fuzz-seeds`
  rewrites, with seat-helper-split Q2's rules. Two more harnesses run by
  those rules: one over the worker's text layout, taking any UTF-8 of at
  most 4,096 bytes through R16 to R19, and one over its parsing of
  property values, taking any string of at most 64 bytes as each kind of
  [Tokens](#tokens), as an offset ([Scene nodes](#scene-nodes)) and as
  each property's `from` and `to`.
- **Q3:** display-core Q3's and scene-workers Q3's limits hold, boot 2's
  with the demo on screen.
- **Q4:** In boot 2, after the demo rows, `core/frame-times` reads at
  least 100 `worker-partial` frames with a p95 of at most 33.0 ms, and at
  least 5 `worker-full` frames with a p95 of at most 150.0 ms; fewer frames
  fail, naming the count.
- **Q5:** `make smoke-test` still meets console-shell Q1.
- **Q6:** Each helper still meets seat-helper-split Q3.
- **Q7:** Every new or changed file passes its guide's linters; the
  manifests, theme and Unicode test data go on the scripts' `# No guide`
  lines.

## Constraints

- **Earlier tasks:** as scene-workers' Constraints say: C++23 on musl with
  `-fno-exceptions`, `-fno-rtti` and `std::expected`; vendored code pristine,
  adapted only through build options and shims in `src/`; zero legacy
  folders; incremental builds.
- **Text:** FreeType and HarfBuzz as gui-toolchain built them, with R7's
  libraries; no ICU.
- **Sandbox:** the worker's allow-list (scene-workers R21) gains no call
  that opens a path, starts a process or signals one; R7's libraries load
  before it enters the sandbox.

## Assumptions

- The test client stays, ported to version 2 (R9), so boot 1's rows and
  references keep proving the scene-workers path; the demo's rows go in boot
  2, whose shipped startup now starts it, so boot 1 needs no new references.
  Not chosen: a third boot, which costs about two minutes of Q5's five.
  Now: desktop Q5: about two minutes of Q5's limit, five minutes then.
- Version 2 replaces version 1 on both interfaces, rather than both being
  spoken, since the generator has one version per schema and every client
  is ours.
- Layout follows CSS flexbox for the listed properties so its behaviour is
  known and testable; wrapping containers and grids come later.
- Keyboard shortcuts use Ctrl, as QEMU's keyboard has no Command key; a
  later settings task can map Super.
  Now: desktop R29: Ctrl is the field keys', Command reaching the guest as
  Super within QEMU's grab, and desktop shortcuts use Super.
  Now: text-editor R42: Ctrl edits no text and is left to apps; Super and
  Alt are the text keys.
- Key repeat's 500 ms and 33 ms are GNOME's defaults, fixed until there are
  settings.
- Buttons don't take focus from a click, as on macOS; fields do.
- The not-responding ping only follows messages to the app (R48), so an
  idle app is never woken and an app that hangs while idle is seen at the
  next event, as on Windows.
- Unattended decision (2026-11-22): a ping follows the last message of
  each worker event, and the toolkit answers it in its place among the
  messages it reads (R48, R53), so a callback that blocks, such as the
  freeze button's, is marked with no timer and R46's idle worker holds.
  Not chosen: a ping every 5 seconds while the app has windows, which
  wakes every idle worker and app (against R46 and scene-workers' idle
  worker); the ping only with a message sent while none is outstanding,
  which never marks the freeze button, as the spike found.
- Unattended decision (2026-11-22): the demo's buttons take two rows,
  `Count`, its label and `Disabled`, then `Freeze for 10 seconds`
  ([Demo window](#demo-window)), so each fits the 312 units inside the
  minimum width. Not chosen: a minimum width of about 520 units, which
  changes the window's 360 and the resize rows; shorter labels; one row
  running past the padding.
- The toolkit is a shared library, as apps share libc++, and is
  single-threaded but for `Post`.
- scene-workers' known risk, that an app can take the focus for its new
  window at any time (its R34, R39), stays open: the only apps are the demo
  and the test client, both ours, and untrusted apps come later.
- The demo's progress bar runs for ever, so its window draws small partial
  frames while shown, also while the app is frozen; boot 1's `idle core`
  row runs without the demo, since scene-workers R66's first display step
  writes its own startup file, so it still holds.
- User decision (2026-11-21): the toolkit's API is mixed, and this task
  builds its retained widget objects with stable identity (R51); the thin
  declarative layer over them comes in a later task. Not chosen: the
  declarative layer in this task; retained objects only; declarative only,
  with state and diffing.
- User decision (2026-11-21): the text clipboard leaves M1 for a later task
  of its own, which this task doesn't name, and drag and drop stays as
  gui.md has it (R1). Not chosen: the clipboard with drag and drop in one
  task after M1; a task of its own straight after this one, still in M1;
  M2, beside input methods.
- User decision (2026-11-21): an app is not responding after 5 seconds,
  marked in the title bar with its content left live (R48, Decorations).
  Not chosen: 2 or 10 seconds; scene-workers' dimming overlay as well.
- User decision (2026-11-21): line breaking and bidi come from libunibreak
  (zlib) and SheenBidi (Apache-2.0), vendored pristine (R7). Not chosen:
  libunibreak with FriBidi (LGPL-2.1-or-later); our own UAX #14, #29 and
  #9; libunibreak only, with no bidi in M1.
- User decision (2026-11-21): fonts fall back through the shipped Noto
  fonts, emoji keeping their advance and drawing nothing (R19). Not chosen:
  painting COLRv1 emoji now; no fallback beyond Inter.
- User decision (2026-11-21): the demo is the full
  [Demo window](#demo-window), and its frames' budget in boot 2 at scale 2
  is a partial p95 of at most 33 ms and a full p95 of at most 150 ms (Q4).
  Not chosen: only gui.md's button, label and field with the list; the full
  window and a checkbox and slider; a 16 ms and 100 ms budget; no budget
  until real hardware.
- User decision (2026-11-21): editing is single-line fields with selection,
  word moves and key repeat, and no undo (R28 to R36). Not chosen: a
  multi-line text area; undo; the caret, BackSpace and arrows only.
- User decision (2026-11-21): animation is state transitions, app
  transitions and timed animations (R43 to R46). Not chosen: the core's
  window open and close animations as well; state transitions only.
- User decision (2026-11-21): scrolling is vertical, by an eased wheel and
  by finger with momentum tested on a fake clock, with an overlay
  indicator, scrolling to the focused control, and a draggable scroll bar
  (R38 to R42, R72 to R75); no horizontal scrolling and no rubber band. Not
  chosen: the same without the scroll bar; the wheel only, momentum later.
- User decision (2026-11-21): windows resize from every edge and corner,
  with two-headed resize cursors and the I-beam over fields (R47, R50). Not
  chosen: the arrow only; the bottom-right corner only.
- User decision (2026-11-21): the demo is a built-in app bundle started
  from a fixed path (R4 to R6). Not chosen: a program in the display bundle
  like the test client; the core reading the manifest's entry.
- User decision (2026-11-21): config-service is merged into master before
  this task's branch is made, so this task builds on its `make docs`,
  Doxygen pin, `scripts/check`'s Doxygen run and `docs/README.md` (its R77
  and R78); all three bundles get the five pages, and only the toolkit a
  `Doxyfile` (R66, R76). Not chosen: this task adding those itself; a
  `Doxyfile` for the display bundle over the generated `app.h` as well;
  docs for the toolkit only.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-22 | R47 | A `resize` the worker's connection can't take is not outstanding; the newest size is sent at the core's next chance, within 16 ms | design-1 project-docs-reviewer 1: under scene-workers R6 a dropped `resize` is never answered, so no further one would be sent |
| 2026-11-22 | R48, Limits | A ping the app connection can't take is kept and sent once it can, outstanding from when it was due; Limits' pending row gains it | design-1 project-docs-reviewer 1: a dropped ping is never answered, which leaves the not-responding mark on a working app |
| 2026-11-22 | R7, Vendored libraries | Pinned at libunibreak 6.1 and SheenBidi 3.0.0; SheenBidi's ABI is 3, `libSheenBidi.so.3` | spike run 1: SheenBidi's soname follows its major version, and `.so.2` was from memory; spike-1 spec-reviewer 22 |
| 2026-11-22 | R48, R53, Assumptions, Smoke test | A ping is due after the last app message of each worker event, sent once the outstanding one is answered; a ping is outstanding from when it is sent or kept; the toolkit answers a ping only after the callbacks of the messages before it; the ping watch ends with the app; boot 2 gains `demo freeze button` | spike-1 spec-reviewer 7, bug-reviewer 1 and 25, architecture-reviewer 6: pressing only the freeze button was never marked; reapprove-1 spec-reviewer 1 |
| 2026-11-22 | R69 | The conformance files gain `GraphemeBreakTest.txt` and `WordBreakTest.txt`, each file's Unicode version is named, and the only cases skipped are libunibreak's own skips | spike-1 spec-reviewer 10 and 21: libunibreak can't match 35 line-break cases, and graphemes and words drive the field keys |
| 2026-11-22 | Demo window, Smoke test, Assumptions | `Freeze for 10 seconds` takes a row of its own, the rows' children `shrink` 0; the boxes gain `resized-freeze` | spike-1 spec-reviewer 11: one row of about 470 units can't fit the minimum width's 312 |
| 2026-11-22 | Limits | Old-size buffers don't count towards a window's 2 until released, and all close with the window; `resized` answers only the outstanding `resize`; `cursor` names an open window | spike-1 spec-reviewer 12 and 17, project-docs-reviewer 4, resource-leak-reviewer 3, security-reviewer 3 |
| 2026-11-22 | R47, R54, R68 | A re-created window keeps its shown size, the core sending `resize`; the toolkit re-creates at the latest `resized` with `seen` 0; scene-workers R47 gains a `Now:` line | spike-1 spec-reviewer 13, bug-reviewer 3 and 27, architecture-reviewer 14 |
| 2026-11-22 | R47 | The bounds include the app connection's 64 Mi device pixels; a refused `resize` is retried within 16 ms of the refusal, with no other try before then | spike-1 bug-reviewer 4 and 11, spec-reviewer 19 |
| 2026-11-22 | Scene nodes | Every hit test uses each node's box as last drawn, its offset's motion and its ancestors' clips included | spike-1 spec-reviewer 14, bug-reviewer 18 |
| 2026-11-22 | Definitions | A decimal's syntax is defined; a thumb is never longer than its node | spike-1 security-reviewer 2, bug-reviewer 8 |
| 2026-11-22 | R25 | A key press of a button ends with `released` and no `clicked` when the focus or the window's keyboard focus leaves first | spike-1 bug-reviewer 12 |
| 2026-11-22 | R42 | A change of `rows` or a removed row makes the wanted range due again | spike-1 bug-reviewer 17 |
| 2026-11-22 | R44 | An `animate` of `duration` 0 ends at its commit | spike-1 bug-reviewer 24 |
| 2026-11-22 | R73 | A press that began outside the bar's band keeps the pointer until its release | spike-1 bug-reviewer 14 |
| 2026-11-22 | App interface, Tree rules | `node-add` gains `before`, so `Insert` places a node among its siblings | spike-1 bug-reviewer 10 |
| 2026-11-22 | Tree rules | `set-transition`, `animate` and `stop-animation` check their window and count as changes before a commit | spike-1 security-reviewer 4, resource-leak-reviewer 2 |
| 2026-11-22 | Worker interface | `scroll`'s finger and continuous amounts are points, rounded and kept in range; `draw-time` is at most 10,000,000 | spike-1 bug-reviewer 9, security-reviewer 6 and 7 |
| 2026-11-22 | Toolkit API | A second `Connect` returns an error | spike-1 resource-leak-reviewer 1 |
| 2026-11-22 | Q4 | Each p95 rests on at least 100 partial and 5 full frames | spike-1 spec-reviewer 20 |
| 2026-11-22 | Frame times | The core classifies a frame against its buffer's area, so `frame` gains no `full-draw` | spike-1 spec-reviewer 8: the spike's worker-set `full-draw` was in no body text, and the core knows each buffer's size |
| 2026-11-22 | Smoke test, Assumptions | `frame time at scale 2` checks the title `Demo`; the `idle core` assumption names scene-workers R66 | spike-1 spec-reviewer 18 |
| 2026-11-22 | Demo window | The Freeze row's wording puts `shrink` 0 on the row's child, the button | reapprove-1 spec-reviewer 2: it could be read as the row's own |
| 2026-11-23 | R69 | `GraphemeBreakTest.txt` and `WordBreakTest.txt` are at 15.1.0, not 15.0.0 | rebuild 1.10: libunibreak 6.1's archive holds those two at 15.1.0 and `LineBreakTest.txt` at 15.0.0; the spec's one version was wrong. Unattended decision: the files are copied as the archive holds them. |
| 2026-11-23 | Theme additions | A `fallback` whose file would make a ninth distinct font file is a `malformed node` too, as an eighth is. | Unattended decision, build batch 2 (entry 2.2): a `fallback` has no token name for `too many fonts`' `<where>`. Not chosen: `too many fonts` with `node <n>`. |
| 2026-11-23 | R17 | With `wrap` `none`, each line wider than the box ends with the ellipsis, as the last shown line of a text cut by `max-lines` does; a `none` line has no other way of being cut by the box's width. | Unattended decision, build batch 2 (entry 2.4). Not chosen: only the last line, which would leave a middle line of a two-paragraph text running past its box. |
| 2026-11-26 | R34, R46 | Edits are made over a layout of the field's current text, worked out when the edit is made, not over the last frame's; R46's 16 ms limit applies only to drawing frames | keyorder diagnosis: keys within one paced frame interval of a moving window landed out of order (`HelXlo` as `HXlloe`) or, in a field the last frame laid no text for, were dropped. Unattended decision: lay out the one field's text at edit time. Not chosen: resolving a frame after each edit, which breaks R46's pacing; keeping a per-field layout in the editor, a second copy of what `frame.cc` lays out. |
| 2026-11-27 | R17, R28, R36, R54, Toolkit API, Default looks, Smoke test | R17 says what `wrap` `none` does; R28 says a key does not restart the blink; R36 says a repeat goes to the window that had the keyboard and the card's keys do not repeat; R54's replay is split into transactions of at most 4,096 changes; `List.SetRowCount` drops the rows past the count; a window's content fills it; the smoke test's regions and the `demo frozen` order are those the script uses | rebuild-1 review: spec-reviewer 1 to 5, bug-reviewer 5 and 6. Unattended decisions: R36 is amended to the core's behaviour (not chosen: repeating the card's keys); the replay is split (not chosen: refusing joins past a replay budget, which would limit a window the toolkit could otherwise hold); `SetRowCount` drops rows (not chosen: refusing the count, which leaves a list that cannot shrink). |
| 2026-11-27 | Smoke test | `demo frozen`'s `frozen-marked` is taken last, after `frozen-scrolled`, while the demo is stopped; the section says which region each reference compares | rebuild-2 review: spec-reviewer 4 and 6 |
| 2026-11-27 | R52 | A turn holding more than a transaction's 4,096 changes (removals can't be refused) is sent as several transactions | rebuild-2 review: bug-reviewer 2. Unattended decision: split, as the replay is (not chosen: a reserve of room the removals may use, which would limit what an app may build) |
| 2026-11-27 | R57, Messages | `Application::LastFailure()` gives why `Run` gave 1; the Messages table lists the demo's lines | review round 1: architecture-reviewer 1, spec-reviewer 10 |
| 2026-11-27 | List, Application, Smoke test, Messages | The List row says `SetRowCount(n)` is refused with `Error::kTooManyChanges`, and drops no row, when the turn has no room for the removals and its own change; the Application row lists `LastFailure()`; the smoke test names the region of `demo-clicked`, `demo-resized`, `frozen-marked`, `demo-resumed` and `killed-hover`; the Messages table gives the version cause, and says a problem that quotes the app's text escapes its control bytes as `\xNN` | rebuild-3 review: spec-reviewer 2, 4, 6, 8 and 9. Not chosen for the List row: dropping "always" alone, which would leave the refusal unsaid |
| 2026-11-28 | Assumptions | The third-boot line gains a `Now: desktop Q5` line: about two minutes of Q5's limit, five minutes then. | desktop R67 (rebuild-1 entry 1). |
| 2026-11-28 | Theme additions | A `Now: desktop R59` line: the desktop's additions are required too, after these. | desktop R67 (rebuild-1 entry 8). |
| 2026-11-28 | R4 | A `Now: desktop R5, R6` line: the core reads the manifest at its start. | desktop R67 (rebuild-2 entry 12). |
| 2026-11-28 | Assumptions | The line on shortcuts using Ctrl gains a `Now: desktop R29` line: Ctrl is the field keys', Command reaches the guest as Super, and desktop shortcuts use Super. | desktop R67 (rebuild-2 entry 16). |
| 2026-11-28 | R6, R8, Process interface | `Now: desktop R10 to R12` lines: `start-test-client` and `start-bundle` in place of `start-app`; `processes` is version 3. | desktop R67 (rebuild-3 entry 18). |
| 2026-11-28 | R5, Messages | A `Now: desktop R32` line on R5 and a `Now: desktop R13` note on the demo's start message: an `app` node names any found app. | desktop R67 (rebuild-3 entry 20). |
| 2026-11-28 | R8, R9, App interface, Worker interface | `Now: desktop R34, R42` lines: `app` and `worker` are version 3; the test client speaks it. | desktop R67 (rebuild-3 entry 22). |
| 2026-11-29 | R57, R58 | `Now: desktop R46` and `Now: desktop R46, R58` lines: the last window closing, or the demo's window, no longer ends `Run` or exits the demo | desktop R67 (rebuild-4 entry 28). |
| 2026-11-29 | R54, Toolkit API | A `Now: desktop R50` line on R54 (the menus and `set-app` join the replay) and a note on the `Image` row (`Alpha`, `SetIcon`) | desktop R67 (rebuild-4 entries 30 and 31). |
| 2026-11-29 | Toolkit API, Accessibility roles | `Now: desktop R67` notes on the `Window` and `Button` rows (the calls entry 32 adds) and under the accessibility roles (the four new ones) | desktop R67 (rebuild-4 entry 32). |
| 2026-11-30 | R4, R58, Demo window, Edition layout | `Now: desktop R57, R58, R60` lines: the demo's manifest names `Toolkit Demo` and its icon, its window is titled `Toolkit Demo`, `reopen` opens its window again, and the image's `demo.app` icons and Files' bundle | desktop R67 (rebuild-5 entry 41). |
| 2026-11-30 | R63, R64, R65, R71, Smoke test | `Now: desktop` lines: `make run` ends showing the desktop, the README says so and names the new bundles, boot 1 runs with the desktop, and boot 2 opens the demo by its tile and gains `frozen-menu` and the `core/apps` check. | desktop R67 (rebuild-6 entries 43, 44 and 47). |
| 2026-11-30 | Toolkit API | A `Now: desktop R73` note on the `Button` row: `OnClicked` also takes a handler given the click count. | desktop R73 (rebuild-1 bug-reviewer 3, the user's decision). |
| 2026-12-06 | Q2 | Each fuzz harness explored runs at least 60 seconds from its seed corpus and its fuzz corpus, and an unchanged harness replays them instead; `FUZZ_ALL=1` explores every harness | fuzz-memory R1 to R6, R20. |
| 2026-12-07 | Out of scope, Definitions (Control), R23, R26, R31, R49, R50, Field keys, Scene nodes, Tree rules, Limits, Accessibility roles, Assumptions | `Now: text-editor` lines: multi-line text areas and undo are built, a `text-area` is a control and a node kind with a field's parent rules and 4 per window, fields and areas take Text keys with Super and Alt in place of Field keys' Ctrl, the I-beam shows over an enabled area, an area's behaviours go on while the app hangs, and Ctrl is left to apps | text-editor R38 |
| 2026-12-08 | R26, R30 | `Now: text-editor` lines: printable text typed with Super or Alt held is not inserted and goes to the app | text-editor rebuild-2 project-docs-reviewer 1 |
| 2026-12-09 | R26, R36, R63, Scene nodes, Accessibility roles | `Now: system-settings` lines: a focused switch takes Space, there is no card for keys to go to, `make run` shows the desktop with System Settings' tile, and the `switch` node and role | system-settings R27. |
| 2026-12-13 | R61 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R71, Smoke test | `Now: system-settings R34` lines: `frame time at scale 2` runs System Settings first, and the `settings` rows follow `worker frame times` | system-settings R34, R27 (build batch 6). |
| 2026-12-13 | Scope, R3, R4, R51, R64, R66, R76 | Paths moved by source-layout. Renamed by source-layout. R3 gains `Now: source-layout R26.` (a library's manifest also holds its library node). | source-layout R14, R36, R39. |
| 2026-12-14 | R22, R23, App interface, Toolkit API | `Now: files-app` lines: version 6 messages `focus-field`, `clear-focus`, `scroll-to-row`, `field-focus` and `first-focus`; `Window::ClearFocus` | files-app R37 to R44 |
| 2026-12-14 | R54, Scene nodes, Tree rules, Accessibility roles, Limits, Theme additions | `Now: spreadsheet` lines: a `grid` node and role, with a `field`'s parent rules, one per window, its limits, and its seven colour roles | spreadsheet R13, R34, R35, R44 (build batch 1). |
| 2026-12-14 | R34, Limits | `Now: spreadsheet R34` lines: a full connection keeps a grid's events and cell answers | spreadsheet R34, R44 (build batch 2). |
| 2026-12-15 | R23, R25, R26 | `Now: spreadsheet` lines: a grid's focus and first focus, the keys a grid and an open edit's fields take in place of traversal, `submitted` and `key` | spreadsheet R20, R21, R34, R44 (build batch 2). |
| 2026-12-16 | Worker interface, Scene nodes | `Now: toolkit-parts` lines: the `cursor` shape `pointer` over an enabled link, and a `box`'s `hidden` | toolkit-parts R70, R74 (build batch 3). |
| 2026-12-17 | App interface, Scene nodes | `Now: toolkit-parts` lines: `joins-undo` on `set-field` and `set-text-area` | toolkit-parts R51 (build batch 4) |
| 2026-12-17 | Toolkit API | `Now: toolkit-parts` notes: `Button::OnClicked`'s handler is given a `Click`, `Key` carries `Modifiers`, and `CreateWindow` takes `WindowOptions` with `CreatePanelWindow` | toolkit-parts R3, R4, R10, R11 (build batch 5) |
| 2026-12-17 | Theme additions | A `Now: toolkit-parts` line: seven more required colour roles, and the tokens `danger`, `danger-hover`, `danger-press`, `link`, `link-visited` | toolkit-parts R28, R38, R72 (build batch 5, entry 5.7). Unattended decision: the hover and pressed fills are tokens of their own, as `accent-hover` is, not a computed mix; not chosen: a role syntax with a shade. |
| 2026-12-17 | Toolkit API | `Now: toolkit-parts` notes: the helpers (R36), `Label::Body` and `Styled` (R18), and the optionals audit (R37): `Container::Remove`, `DocumentController::Start`, `BundleFolder`, `Environment::bundle`, `FoundAppInfo::icon` and `MenuItemInfo::title` | toolkit-parts R18, R36, R37 (build batch 5) |
| 2026-12-17 | Toolkit API | `Now: toolkit-parts` notes: `List` gains a selected row, `OnSelected`, keys and type-ahead (R6 to R8), and `Application::Watch` (R17) | toolkit-parts R6, R7, R8, R17 (build batch 5) |
| 2026-12-18 | R49, R50, R58, Accessibility roles, Cursors, Demo window, Reference cases, Smoke test | `Now: toolkit-parts` lines: panel windows and dialogs, the pointing hand, the `link` role, the demo's tab view, undo and run, the new and retaken reference cases and the four smoke rows | builder (batch 9): toolkit-parts R2 |
| 2026-12-22 | R24, Theme additions | `Now: toolkit-showcase` lines: the focus ring and a focused field's border are the orange `focus` token in every window; nine choice roles and `font.heading` are required too | toolkit-showcase R45, Stock widgets (build batch 1, entry 1.4) |
| 2026-12-26 | Accessibility roles | A `Now: toolkit-polish R18, R50` line: also `menu-item-checkbox`, and a control's label is its linked labels' texts | toolkit-polish rebuild-1 project-docs-reviewer 1 |
| 2026-12-25 | R24 | A `Now: toolkit-polish R21, R53, R55` line: a grid with a selected cell draws no ring, a container's ring follows only its rounded corners, and a widget's ring can be turned off | toolkit-polish R41 (build batch 4, entry 4.3) |
| 2026-12-23 | Scene nodes | A `Now: toolkit-showcase R25` line: a checked item has a 16-unit check column holding the check mark | toolkit-showcase R25 (build batch 2, entry 2.7) |
| 2026-12-23 | Accessibility roles | A `Now: toolkit-showcase` line: also the roles `checkbox`, `radio-group`, `radio`, `select`, `separator` and `heading`, and a tooltip is the accessible description | toolkit-showcase R22, R23, R47 (build batch 3, entry 3.3) |
| 2026-12-24 | R23, R26, App interface, Demo window, Reference cases, Smoke test | `Now: toolkit-showcase` lines already in the spec without a row: a stack sidebar's search field takes no first focus (R31); the keys of R4 and R24 on the new widgets; `app` version 9 and its messages (Q2); the 900 × 640 demo window of the sidebar; the demo reference cases; the demo smoke rows | docs-reviewer rebuild-1, toolkit-showcase R31, R43, R44 |
| 2026-12-24 | Messages | A `Now: adoption R2` line: two more lines, the pinned-places service unreachable and its config unwatchable, after which the demo carries on | adoption R2, build batch 3, entry 2. |
| 2026-12-24 | R3 | A `Now: app-framework R6` line: the toolkit also links the undo library | builder (app-framework batch 2) |
| 2026-12-29 | R30 to R35, R49, App interface | `Now: file-tracking` lines: the toolkit edits fields, `kNoMemory` replaces `stale`, a hung app's keys wait in order | file-tracking entry 26 (evidence fix) |
| 2026-12-29 | R35 | The `Now:` line names the refusal `kNoMemory`, its value unchanged with `kStale` kept declared, not `kMemory` (ADR 0016's stable ABI) | file-tracking rebuild-1 project-docs-reviewer 3 |
| 2026-12-29 | Scene nodes (`field`), Limits | `Now: file-tracking` lines on the `field` row (`seen` gone) and the pending-messages Limits row (no `edited`; input kept in order to 1,024) | file-tracking rebuild-1 project-docs-reviewer 5 |
| 2026-12-29 | R28 | A `Now: file-tracking R39, R44 to R46` line: the toolkit edits a field and places its caret; the worker draws and blinks it | file-tracking entry 26 |
| 2026-12-30 | R23, R24, Scene nodes (`grid`), Tree rules | `Now: grid-cell-editor` lines: the grid's cell editor takes no traversal focus while closed and draws no ring; `bar` is `linked-field`; a `grid` holds one `field` child | grid-cell-editor R14, build batch 5, entry 5.1 |
| 2026-12-30 | R48, Limits | `Now: steadier-speed-checks` lines: a `pong` may also answer the oldest settle ping, which is never the watch's ping | steadier-speed-checks R19, R21 (build batch 10, entry 10.2) |
| 2026-12-31 | Smoke test | The row `demo animates` settles after the `Progress bar` click and takes dumps until three in a row match outside the `controls-progress` box; it no longer names the `digits` box | smoke-flakes R4 |
| 2026-12-31 | R24 | A `Now: grid-editor-follow-ups R14, R18` line: the outline marks the grown cell editor | grid-editor-follow-ups R23 |
| 2026-12-31 | Definitions, R24, R26, R38, R40, R41, R72 to R75, Scene nodes, Layout properties, Tree rules, Limits, Accessibility roles, Theme additions, Worker interface | `Now: canvas-slider` lines: sliders and pointer areas, two-way scroll views, sizes to 32,768 and modifiers on `scroll` | canvas-slider R33, entry 7.7 |
| 2026-12-31 | R74, R75 | `Now: canvas-slider R9` lines: a core restart ends a thumb's drag and a held page | rebuild-3 project-docs-reviewer 1 |
| 2026-12-31 | Reference cases, Smoke test | `Now: canvas-slider R35` lines: the `icons-` boxes and two more rows | canvas-slider R33, rebuild-4 project-docs-reviewer 2 |
| 2027-01-01 | Theme additions | A `Now: slider-follow-ups R14` line: the tick marks' theme roles | slider-follow-ups R26 |
| 2027-01-01 | R26, Scene nodes, Limits | `Now: controls-state-in-app-part-1` lines: radio arrows and Space, the `switch` node without `seen`, and kept clicks and divider input | controls-state-in-app-part-1 R23 |
| 2027-01-01 | R26, Toolkit API, Accessibility roles | `Now: basic-widgets` lines: a progress bar's value and percentage, Up and Down on a number field, and the names of the new widgets' parts | basic-widgets R46 |
