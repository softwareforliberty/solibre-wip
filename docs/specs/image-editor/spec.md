# Spec: image-editor

## Summary

The desktop gains **Image Editor**, a basic raster image editor: one RGBA
canvas per document window, eight tools, primary and secondary colors,
undo, zoom and PNG files other systems open. Its File menu, Open and Save
windows, messages and atomic save are Text Editor's. The toolkit gains
three color widgets later apps reuse, modeled on macOS: `ColorWell`,
`Palette` and one non-modal `ColorPicker` window per app; and the means
Image Editor needs that the toolkit lacks: `PointerArea`, `Slider` and
scrolling across. PNG is read and written by vendored libpng and zlib.
gui.md changes first (R1). The users are the user, through `make run`; app
authors, through the toolkit; and the developer, through
`make smoke-test`.

## Scope

**In scope:**

- `docs/architecture/gui.md`, changed first (R1).
- `src/services/org.solibre.display/`: the `app` and `worker` interfaces'
  version 6: pointer areas' regions, the `slider` node, scrolling across;
  the theme.
- `src/libraries/org.solibre.toolkit/`: `Color`, `ColorWell`, `Palette`,
  `ColorPicker`, `PointerArea`, `Slider`, and `ScrollView` scrolling across.
- `src/applications/org.solibre.text-editor/`: its document handling
  moved, unchanged in behavior, to the internal code
  `src/internal/org.solibre.documents/`, which both apps compile in.
- New bundles: `src/applications/org.solibre.image-editor/`, and libpng and
  zlib under `src/libraries/` with their `vendor/libraries/*/get.sh` pins.
- Component docs, `docs/README.md`, the Makefile, `scripts/check`,
  `scripts/audit`, the smoke test, tests, references, fuzz seeds, the
  README, `GLOSSARY.md`, `config/kind-map.txt`, and the edits to earlier
  specs R44 names.

**Out of scope** (each goes on gui.md's Deferred list, R1):

- Custom colors kept through `org.solibre.config` and shared across apps.
- Selections, cut, copy and paste.
- Layers, editing transparency, blend modes.
- A text tool; resizing, cropping, rotating and flipping the canvas.
- Tablet pressure; filters and adjustments; any format but PNG.
- An eyedropper that reads other windows' pixels.
- Files opening PNG documents in Image Editor (an `opens="png"` manifest
  value and Files routing by type).

## Definitions

- **gui.md, the earlier specs and their terms** (core, worker, app
  connection, window, protocol error, scale, unit, control, taken, boot 1
  and 2, toolkit, found app, focused app, `core/apps`, Files): as
  system-settings defines them. "text-editor R24" is that spec's R24.
- **App, manifest, document, shortcut, item, quit, force quit, reopen,
  home folder, switch, color well, palette, color picker, canvas, slider,
  pointer area, Image Editor:** as `GLOSSARY.md` defines them, the last
  seven being added to it with this spec.
- **Document window:** Image Editor's window of one document. An
  **untitled** document has no file yet.
- **Pixel:** one RGBA value of the canvas, 8 bits a channel, straight
  (not premultiplied) alpha. **(x, y)** is the pixel x across and y down
  from the canvas's top left, from 0; its **center** is (x + 0.5, y + 0.5).
- **Zoom:** 100%, 200%, 400% or 800%: each pixel shown as a square of 1, 2,
  4 or 8 units, scaled nearest-neighbor, never smoothed.
- **Pointer pixel:** the pixel under the pointer: floor of the pointer's
  place on the canvas in units divided by the zoom's units per pixel. It
  may lie outside the canvas.
- **Drawing color:** the primary color for a left press, the secondary for
  a right one. Colors are opaque RGB; drawn as a pixel, alpha 255.
- **Drag:** a press of the left or right button on the canvas, the
  motions while it is held, and its release. A press of the other button
  during a drag is ignored.
- **Laying down** color c at coverage k (0 to 1) on a pixel p sets each of
  its four channels to round(k × c + (1 − k) × p), c's alpha being 255.
- **Stroke path:** the polyline through the centers of a drag's pointer
  pixels, in order. **Stroke coverage** of a pixel for size d:
  clamp(d / 2 + 0.5 − e, 0, 1), e being the distance from its center to
  the path. A stroke lays down its color once at each pixel's coverage, so
  where it crosses itself it is no darker.
- **Undo step:** what one drag, Clear Canvas or fill changed: the pixels of
  the smallest rectangle holding every changed pixel, before and after. A
  change that changes no pixel makes no step.
- **Edited:** a document whose position in its undo steps isn't the one at
  its last open, new or save, or whose step at that position was dropped.
- **Display name of a file:** as text-editor defines it.
- **Hex color:** `#rrggbb`, two lowercase hex digits a channel.
- **Size limit:** each side 1 to 4,096 pixels.

## Requirements

### Documents first

- **R1:** The task's first commit after its spec and design changes only
  gui.md and the tests that quote the lines it changes: Goals' third-party
  list gains image file decoding (libpng and zlib); Service-side behaviours
  gains **Sliders**, which move at once and tell the app, as switches flip,
  and scrolling across as well as down; Scene and theme model says a region
  may report the pointer's place and button while pressed; Task sequence
  gains `image-editor` (large: Image Editor, the color widgets, `Slider`,
  `PointerArea`, scrolling across, vendored libpng and zlib) as row 9,
  `terminal` becoming 10; Deferred lists every Out of scope item above,
  and its text-editing item's "horizontal scrolling and unwrapped lines"
  becomes "horizontal scrolling of text areas and unwrapped lines".

### Display and toolkit additions

- **R2:** A `region` with `track` true is a pointer area's region. A left
  or right press on it starts a drag: the worker sends `pointer` `press`, then
  `motion` for each pointer motion while that button is held, wherever the
  pointer is (the core's window grab), then `release` at its release. Each
  carries the button, the place in units from the region's top left (which
  may be negative or past its size), and whether Shift was held. A press
  of another button during a drag, a middle press, and motion with no drag
  send nothing. Such a region sends no `region` messages.
- **R3:** While the connection can't take them, the worker keeps up to
  1,024 `motion`s of a drag; a further one replaces the newest kept. It
  never drops a `press` or `release`. When the region's window closes
  during a drag, nothing more is sent for it.
- **R4:** A `slider` node ([Scene nodes](#scene-nodes)) is a control drawn
  as [Theme additions](#theme-additions) say. A left press on it sets its
  value to the one under the pointer and a drag moves it; Left and Down
  lower it by 1, Right and Up raise it by 1, Home and End set `min` and
  `max`, all taken while it is focused. Each change shows in the next frame
  without the app and sends `slid` with the value and the slider's next
  serial, from 1. The value under the pointer is
  round(`min` + (x − a) / (b − a) × (`max` − `min`)), clamped, a and b
  being the knob center's first and last places. While the connection
  can't take them, the worker keeps only the newest `slid` of each slider.
  A disabled slider takes no press, key or focus.
- **R5:** A `set-slider` whose `seen` is the slider's latest serial (or 0
  before its first change) sets its value; with an older `seen` its value
  is ignored and its other properties apply; a newer `seen`, or `min` not
  below `max`, is a protocol error. A value outside `min` to `max` is
  clamped.
- **R6:** A `scroll` node scrolls across as R38 to R41 and R72 to R75 of
  toolkit-demo say it scrolls down: by `dx`, its content's offset across
  from 0 to its content's width less its own, with a scroll bar along its
  bottom edge. Content no wider than the node scrolls nothing across, as
  before. A wheel event with Shift held and `dx` 0 scrolls across by its
  `dy` instead of down. When both bars show, each stops short of the
  square where they would meet, which shows the node's background.
- **R7:** While the app is not responding, stopped or gone, R2 to R6 go
  on in the worker; what a drag or a slider's value does waits for the app.
- **R8:** The toolkit gains [Toolkit API](#toolkit-api)'s `PointerArea`,
  `Slider` and `ScrollView` changes. `Slider` follows `slid` as `Switch`
  follows `flipped` (system-settings R14, R32), calling `OnChanged` only
  for a value differing from `Value()`. Making a `Slider` or `SetRange`
  with `min` not below `max`, or a bound outside −32,768 to 32,767, fails
  with `Error::kOutOfRange`, changing nothing and sending nothing; adding a
  33rd slider to a window fails with `Error::kTooManySliders`. `SetValue`
  clamps a value outside the range.

### Color widgets

- **R9:** `Color` parses a hex color, with or without its `#` and in either
  case, and refuses any other text with `Error::kColorInvalid`; it prints
  as a hex color.
- **R10:** A `ColorWell` shows its color ([Color well](#color-well)),
  `#000000` until set. A
  left click on it, or Space while it is focused, makes it the app's
  **active well** and shows the app's picker, raising it when shown.
  `SetColor` changes its color calling no `OnChanged`; while it is active
  the picker then shows that color.
- **R11:** A `Palette` shows its colors as a grid of swatches
  ([Palette](#palette)), and calls `OnPicked` with the swatch's index and
  button on a left or right click on one. With no colors set it holds
  [Default palette](#default-palette)'s in 10 columns. Its swatches take
  no focus.
- **R12:** The app's picker is one `Colors` window ([Colors
  window](#colors-window)), not modal: every other window of the app goes
  on taking input while it is shown. It is made on the first activation and
  shown until closed. Each change made in it sets the active well's color
  at once and calls that well's `OnChanged` with it.
- **R13:** The picker's controls all show the active well's color: its
  palette swatches set it on a left or right click; the hue/saturation
  area sets hue and saturation from the pointer while a left drag lasts,
  keeping value ([Colors window](#colors-window)); each slider sets its
  channel; the hex field sets the color at each edit whose text `Color`
  parses (R9), leaving its text as typed, and when the color changes
  otherwise shows the new hex color. Text `Color` refuses changes nothing.
- **R14:** The picker keeps its own hue, saturation and value (H 0 to 360,
  S and V 0 to 100, integers). An HSV change sets R, G, B by the standard
  HSV to RGB conversion, each channel rounded to the nearest integer. Any
  other change sets H, S, V from R, G, B the same way, rounded, but keeps
  H while S or V is 0, and keeps S while V is 0. Acceptance: `#ff8000`
  shows H 30, S 100, V 100; then V 0 gives `#000000`, and V 100 again
  gives `#ff8000`.
- **R15:** The active well shows the active-well ring, and no other does.
  When the active well is destroyed, as when its window closes, the picker
  stays shown, edits no well and keeps showing its color, until a well is
  activated. Closing the picker leaves no well active.

### Image Editor: the app

- **R16:** Image Editor is the program `image-editor` in the built-in app
  bundle `/system/current/applications/image-editor.app/`, built from
  `src/applications/org.solibre.image-editor/` in the namespace
  `solibre::imageeditor`, linking the toolkit, libpng and zlib, using only
  the toolkit's public API, the headers of Files' `browse/` library and
  the `org.solibre.documents` internal code, and libpng's `png.h`, and meeting
  gui-toolchain R40. Its manifest is
  `app id="org.solibre.image-editor" name="Image Editor" entry="image-editor" icon="image-editor"`.
  It doesn't handle Settings.
- **R17:** At its start and on `reopen`, Image Editor opens an untitled
  document window of 800 × 600 white pixels (`#ffffff`, alpha 255) without
  asking. New shows the [New Image window](#new-image-window); its Create
  opens an untitled document window of that size, all white.
- **R18:** A document window is as [Document window](#document-window)
  says, titled as text-editor R20 says. Its tool, size, Filled, colors and
  zoom are its own, starting as Brush, 8, off, `#000000` primary, `#ffffff`
  secondary and 100%.
- **R19:** Image Editor's menus are as [Menus](#menus) says. Every item but
  New and Open… acts on the document window that last had keyboard focus,
  and is disabled while Image Editor has none; Undo and Redo are also
  disabled with nothing to undo or redo.

### Canvas

- **R20:** The canvas shows its pixels at the zoom, each transparent or
  part-transparent pixel over a checkerboard of 8-unit squares of
  `#ffffff` and `#d0d0d0`. It sits at the scroll view's top left, scrolling
  down and across when wider or taller than the view (R6); the rest of the
  view is filled with `canvas.surround`.
- **R21:** A zoom change keeps the pixel at the center of the shown part
  at its center, as far as the scroll range allows.
- **R22:** A press on the canvas's place in the view starts a drag with
  the window's tool; a press outside the canvas starts none. A drag draws
  only within the canvas, its pointer pixels outside it included in its
  path. While a drag lasts, menu items and keys that change the canvas or
  the tool (R19, R23) do nothing. Save, Save As…, Close Window, the
  window's close button, Super+W and quitting, during a drag, first end it
  as its release would, its changes, if any, becoming the undo step as at
  a release, then act; that drag's later events are ignored.
  The canvas shows each drag's result as it goes; a drag's changes are one
  undo step at its release.
- **R50:** A drag that can't get the memory it needs from its press to its
  release, its undo step's pixels included, is taken back: its pixels
  return to what they were at its press, it makes no undo step, the
  document stays Edited or not as it was, and its window as it was, its
  later events are ignored, and No memory for drawing ([Alerts](#alerts))
  shows. At an early end (R22), the alert shows first and the action then
  goes ahead.

### Tools

- **R23:** The tool strip ([Document window](#document-window)) chooses
  one tool; a click on a tool's button makes it the window's tool. The
  size slider sets the size, 1 to 64, for Brush, Eraser and shapes'
  outlines, and is enabled only for Brush, Eraser, Line, Rectangle and
  Ellipse; the Filled switch, enabled only for Rectangle and Ellipse,
  chooses filled shapes.
- **R24:** **Pencil** sets each pixel of the 8-connected Bresenham line
  between successive pointer pixels, the first pointer pixel included, to
  the drawing color.
- **R25:** **Brush** lays down the drawing color over the drag's stroke
  path at its stroke coverage for the size. Acceptance: size 1 at one
  pointer pixel changes that pixel alone; size 9 changes no pixel whose
  center is over 5 from the path and sets every pixel within 4 exactly.
- **R26:** **Eraser** is Brush with `#ffffff` for either button.
- **R27:** **Line**, **Rectangle** and **Ellipse** draw from the press's
  pointer pixel s to the current one t, shown while the drag lasts and laid
  down at its release. With Shift held at the latest event, t moves:
  for Line, to the nearest of the 8 directions from s (across: zero its
  down part; down: zero its across part; diagonal: both parts' magnitudes
  the larger of the two, their signs kept); for Rectangle and Ellipse, so
  both parts' magnitudes are the larger, a zero part taking the sign +
  (down or right).
- **R28:** An outline lays down the drawing color at the stroke coverage,
  for the size, of a path: Line's, the segment s to t's centers;
  Rectangle's, the four edges between the centers of its corners s, t,
  (sx, ty) and (tx, sy); Ellipse's, the axis-aligned ellipse through those
  four edges' midpoints, its coverage within 1/8 of the stroke coverage's.
  An Ellipse whose s and t share a row or column is the segment between
  their centers, drawn as Line's outline of it, at size 1 when Filled.
- **R29:** Filled, except as R28 says for a flat Ellipse, Rectangle sets every pixel whose center is in the closed
  rectangle of those four centers to the drawing color; Ellipse lays down
  the drawing color at coverage 1 on pixels whose center is inside the
  ellipse shrunk by 0.5, 0 outside it grown by 0.5, and between, within
  1/8 of 0.5 less the center's signed distance to the ellipse.
- **R30:** **Fill bucket**, on a press, sets each pixel 4-connected to the
  pointer pixel through pixels equal in all four channels to it, itself
  included, to the drawing color. A press outside the canvas does nothing.
- **R31:** **Eyedropper**, on a press and each motion of a drag inside the
  canvas, sets the primary color (left) or secondary (right) to the
  pointer pixel's R, G, B, its alpha ignored. It changes no pixel and makes
  no undo step.

### Color in Image Editor

- **R32:** The document window's primary and secondary colors are its two
  `ColorWell`s; a change made in the picker sets that color. A left click
  on a palette swatch sets the primary color, a right click the secondary.
  A drag keeps the drawing color it began with.

### Edit

- **R33:** Undo restores the pixels of the window's last undo step to
  their before, Redo those of the last undone to their after; a new step
  drops every redo. A document keeps at most 100 steps and at most 256 MiB
  of their pixels, dropping the oldest steps to stay within both. When the
  history can't keep a step whose pixels are already made (a drag short
  of memory for its step's pixels is R50's, Clear Canvas's R34's), its
  change stays made, every step is
  dropped, and the document stays Edited.
- **R34:** Clear Canvas sets every pixel to `#ffffff`, alpha 255, as one
  undo step. When it can't get the memory for that step's pixels, no pixel
  changes, the undo steps and Edited stay as they were, and No memory for
  clearing ([Alerts](#alerts)) shows.

### Documents and files

- **R35:** Close Window, Save, Save As…, Open…, the Save changes alert and
  quitting act as text-editor R21 and R24 to R28 and its [Save and Open
  windows](../text-editor/spec.md#save-and-open-windows) say, with Image
  Editor's canvas for its text, the name field starting `Untitled.png` for
  an untitled document, and alerts titled `Image Editor`. A quit also
  closes the New Image window and the picker as Escape does.
- **R36:** Save writes a PNG of the document's pixels as they stood at the
  pick: 8-bit RGBA, not interlaced, holding only `IHDR`, `IDAT` and `IEND`
  chunks, atomically as text-editor R24 and R25 write.
- **R37:** From Open…, Image Editor opens the path as text-editor R22
  says, with these alerts ([Alerts](#alerts)) in place of Not text: one
  that doesn't start with the PNG signature shows Not PNG; one whose `IHDR`
  gives a side past the size limit shows Too large, its pixels never
  decoded; one with any other decoding error, a truncated file or a bad
  critical chunk CRC included, shows Damaged. A document window opens only
  for a whole image.
- **R38:** An opened PNG of any bit depth and color type becomes pixels:
  gray as R = G = B; palette by its entries; a `tRNS` chunk giving alpha
  (each palette entry's, or 0 for the one gray or RGB key, else 255); no
  alpha as 255; samples of n bits scaled to 8 as round(v × 255 / (2ⁿ − 1)).
  Interlaced files open. Gamma, color profile and other ancillary chunks
  are ignored: pixels are taken as stored.
- **R39:** Image Editor's failure lines are as text-editor's, with
  `image-editor:` for `text-editor:` ([Messages](#messages)).

### Libraries

- **R40:** libpng and zlib are vendored as the other libraries are
  (gui-toolchain R7): each pinned in `vendor/libraries/<bundle>/get.sh`
  ([Vendored releases](#vendored-releases)); built from its unchanged
  release sources, out of tree, adapted only by build settings and files in
  `src/` (source: research/libpng-zlib-build.md); each a private library
  bundle, libpng linked by Image Editor alone and zlib by libpng alone.
  Their bundle ids are `org.libpng` and `net.zlib`.
- **R41:** Once both are pinned, `scripts/scan-dev-image` passes, each
  finding fixed as the README says, before the task merges.

### Theme, build, docs and documents

- **R42:** The shipped theme gains [Theme additions](#theme-additions);
  display-core's, scene-workers' and toolkit-demo's theme rules hold with
  them.
- **R43:** The edition image gains exactly [Edition layout](#edition-layout)'s
  entries; a no-change build runs no step of Image Editor, its icons,
  libpng or zlib; editing a toolkit source relinks only what links it.
- **R44:** gui.md's other sections hold: no Wayland or X11 path, no
  exceptions, no new library in the core, the helpers or the worker. Each
  earlier spec requirement or section this task changes gains a
  `Now: image-editor R<n>` line and a change log row, rewriting none:
  toolkit-demo R38 to R41, R72 to R75, Scene nodes and Accessibility roles
  (R6, R2, R4); text-editor's and system-settings' lines naming `terminal`
  task 9; desktop's Edition layout and Reference cases (`desktop scale 2`,
  five tiles); source-layout's Layout and Visibility tables (`org.libpng`
  private, linkers `org.solibre.image-editor`; `net.zlib` private, linkers
  `org.libpng`); and each other the design finds. `config/kind-map.txt`
  pairs each of the three new bundles with its kind, and
  `org.solibre.documents` with `internal` (ADR 0015).
- **R45:** `make run` ends showing the desktop with an Image Editor tile,
  every behavior of R2 to R39 and R50 working under the host's mouse and keyboard.
- **R46:** The README says how to draw and save a picture in Image Editor,
  and its layout section names the new bundles.
  `src/applications/org.solibre.image-editor/docs/` holds `README.md`,
  `tutorial.md`, `how-to.md`, `reference.md` and `explanation.md`, for its
  users, the explanation saying how it uses libpng and zlib; the toolkit's
  and the display's pages cover this task's additions; the libpng and zlib
  bundles have no `docs/`, as the other vendored libraries have none;
  `docs/README.md` links the new pages and this spec's folder. The
  toolkit's `Doxyfile` covers its new public headers by toolkit-demo R76's
  rules. `GLOSSARY.md` gains the seven terms Definitions names as added,
  each in the form of its other entries, with an _Avoid:_ line.

### Testing

- **R47:** Native tests cover R2 to R8 against fake clocks; the color
  widgets (R9 to R15) against a fake worker; and Image Editor's tools,
  undo, menus, PNG reading and writing, saves and alerts (R16 to R39, R50)
  against fakes of the toolkit and the file system, failing allocations
  included, with PNG files of every color type and bit depth, interlaced,
  with `tRNS`, truncated, oversized and corrupt.
- **R48:** The gate runs [Reference cases](#reference-cases) natively;
  `make update-references` rewrites them and the boxes files.
- **R49:** Boot 2 runs [Smoke test](#smoke-test)'s rows; every reference
  showing the dock is retaken with Image Editor's tile.

## Interfaces

### App interface

`app`, version 6. Version 5's messages stay, with these changes; the
`worker` interface's version 6 carries what the worker needs of them, and
the design names its messages.

| Message | From | Fields |
| --- | --- | --- |
| `node-add` | app | `kind` also `slider` |
| `set-region` | app | version 5's, and `track` (R2) |
| `set-scroll` | app | version 5's, and `keep-center` (boolean, default false): at a commit that changes the content's size, the offsets are scaled so the content's point at the view's center stays there, clamped (R21) |
| `pointer` | worker | `window`, `region`, `kind` (`press`, `motion`, `release`), `button` (`left`, `right`), `x`, `y` (units, signed, −1,048,576 to 1,048,576, a place beyond clamped to that range), `shift` (R2) |
| `set-slider` | app | `window`, `node`, `seen`, then [Scene nodes](#scene-nodes)' properties of a `slider` (R5) |
| `slid` | worker | `window`, `node`, `serial`, `value` (R4) |

### Scene nodes

| Kind | Properties | Children |
| --- | --- | --- |
| `region` | version 5's; `track` (R2) | none |
| `slider` | common; `min`, `max`, `value` (each −32,768 to 32,767); `enabled`; an `auto` width or height is 160 or 24 units | none |
| `scroll` | as before; its content may be wider than it (R6); `keep-center` (R21) | as before |
| every kind | `x`, `y`, `width`, `height` and the `min-` and `max-` sizes up to 32,768 units, not 8,192 (Constraints) | as before |

Tree rules: a `slider`'s parent rules are a `field`'s. Accessibility roles
gain `slider`, `color-well` and `swatch`.

### Toolkit API

| Class | Calls |
| --- | --- |
| `Color` | `r`, `g`, `b`, each 0 to 255; `Parse(text)`, or `Error::kColorInvalid` (R9); `Hex()`; `==` |
| `PointerButton` | a new enum: `kLeft`, `kRight` |
| `PointerArea` | a `region` with `track` true (R2); `OnPointer(handler(const PointerEvent &))`, `PointerEvent` holding `kind` (`kPress`, `kMotion`, `kRelease`), `button` (a `PointerButton`), `place` (`Point`, units), `shift` |
| `Slider` | `Slider::Make(min, max, value) -> std::expected<std::unique_ptr<Slider>, Error>`; `SetRange`, `SetValue`, `Value()`, `SetEnabled`, `OnChanged(handler(int))`; errors as R8 says. Default look: the `slider` node, 160 × 24 |
| `ScrollView` | its content may be wider than it, and scrolls across (R6); `SetKeepsCenter(bool)`, `keep-center`, off by default (R21) |
| `Widget` | places and sizes up to 32,768 units |
| `ColorWell` | made with the `Application`; `SetColor`, `GetColor()`, `SetEnabled`, `OnChanged(handler(Color))` (R10). Default look: [Color well](#color-well) |
| `Palette` | `SetColors(span<const Color>, columns)`, 1 to 256 colors and 1 to 32 columns, else `Error::kOutOfRange`; `OnPicked(handler(std::size_t index, PointerButton))`; `DefaultColors()` (R11) |
| `ColorPicker` | `ColorPicker::Of(application)`, the app's one picker: `IsShown()`, `Close()`, `ActiveWell()` (a `ColorWell *`, or null) (R12, R15) |
| `Error` | gains `kColorInvalid` and `kTooManySliders` |

New names, `Color` among them, are spelled American; the toolkit's and
protocol's existing British names (`SetColour`, `kCentre`, `colour`,
`centre`) stay as they are, for a later rename task.

### Color well

A box, 32 × 32 units by default, radius `field.radius`, border 1 unit
`color-well.border`, showing its color in an inner box inset 3 units.
Active, its border is 2 units `focus.ring`. It is a control: focus ring,
hover and disabled as a button's. Its label is its hex color until
`SetLabel` sets one.

### Palette

A grid of `columns` columns, each swatch 16 × 16 units with a 1-unit
`swatch.border` border, gap 2 units, filled with its color; its label its
hex color.

### Default palette

20 colors, two rows of 10, for Image Editor's bottom bar and the picker's
swatches:

```text
#000000 #7f7f7f #880015 #ed1c24 #ff7f27 #fff200 #22b14c #00a2e8 #3f48cc #a349a4
#ffffff #c3c3c3 #b97a57 #ffaec9 #ffc90e #efe4b0 #b5e61d #99d9ea #7092be #c8bfe7
```

### Colors window

An ordinary window of the app, titled `Colors`, 280 × 520 units, not
resizable. A column padded `card.padding`, gap `card.gap`: a `Palette` of
the default colors in 10 columns; the hue/saturation area, 232 × 160 units,
hue from 0 at its left to 360 at its right, saturation from 100 at its top
to 0 at its bottom, drawn at value 100, with a ring marking H and S; at a
pointer place x across and y down from its top left, in units, H is
round(360 × x / 232) and S round(100 − 100 × y / 160), each clamped to
its range; six
rows of a label (`R`, `G`, `B`, `H`, `S`, `V`), a `Slider` (0 to 255 for R,
G, B; 0 to 360 for H; 0 to 100 for S, V) and its value; then `Hex` and a
field of at most 7 bytes. With no active well, it shows the last color it
edited, `#000000` at first. Escape, its close button and Super+W close
it (R15).

### Document window

960 × 680 units, minimum 560 × 420, resizable. A column: a row holding the
tool strip, 168 units wide, then a `ScrollView` of the canvas, growing;
then the bottom bar.

- **Tool strip:** a column padded `card.padding`, gap `card.gap`: a grid of
  two columns of 36 × 36 tool buttons, each an icon of 24 units labeled
  with its name: Pencil, Brush, Eraser, Line, Rectangle, Ellipse, Fill,
  Eyedropper; the chosen tool's filled `tool.fill.selected`, the others
  `tool.fill`. Then a row of `Size` and `<n> px`, above the size slider
  (1 to 64), which fills the column, 120 units wide; then a `Switch`
  `Filled`.
- **Bottom bar:** a row padded `card.padding`, gap `card.gap`, aligned
  `centre`: the primary well, the secondary well, the palette in 10
  columns, and at the end the zoom, such as `200%`.

### New Image window

An ordinary window of Image Editor, titled `New Image`, 320 × 180 units,
not resizable, one at a time, raised when asked for again. A column padded
`card.padding`, gap `card.gap`: rows `Width:` and `Height:` each with a
field of at most 4 bytes, holding `800` and `600`, the width's focused;
`pixels` after each; then `Cancel` and `Create` aligned `end`. Create is
enabled while both are whole numbers within the size limit, no leading
zero; Enter in a field presses it while enabled; Escape, Cancel, its close
button and Super+W close the window doing nothing. Create closes the
window, then opens the document (R17), or shows No memory for New; when
the display refuses the document window, nothing opens and Image Editor
carries on, as text-editor R22 says.

### Menus

`File` as text-editor's [File menu](../text-editor/spec.md#file-menu),
New showing the New Image window. `Edit`: `Undo` (Super+Z), `Redo`
(Super+Shift+Z), a separator, `Clear Canvas`; as text-editor R43 says,
Undo's shortcut then takes Super+Z from Image Editor's fields too. `View`:
`100%` (Super+1), `200%` (Super+2), `400%` (Super+3), `800%` (Super+4).

### Alerts

text-editor's [Alerts](../text-editor/spec.md#alerts), titled
`Image Editor`, with Not text replaced by:

| Alert | Text | Buttons |
| --- | --- | --- |
| Not PNG | `“<name>” can't be opened because it isn't a PNG image.` | OK |
| Too large | `“<name>” can't be opened because it is larger than 4,096 × 4,096 pixels.` (the size limit) | OK |
| Damaged | `“<name>” can't be opened because it is damaged.` | OK |
| No memory for New | `There isn't enough memory for a <w> × <h> image.` | OK |
| No memory for drawing | `There isn't enough memory to finish this drawing.` (R50) | OK |
| No memory for clearing | `There isn't enough memory to clear the canvas.` (R34) | OK |

No memory for New, No memory for drawing and No memory for clearing change
no document.

### Theme additions

| Kind | New |
| --- | --- |
| Color role | `slider.track` `line`; `slider.fill` `accent`; `slider.knob` `on-accent`; `slider.knob.border` `win-line`; `slider.fill.disabled` and `slider.track.disabled` `disabled`; `color-well.border` `win-line`; `swatch.border` `line`; `tool.fill` `panel`; `tool.fill.hover` `row-hole`; `tool.fill.selected` `selection`; `canvas.surround` `panel` |

A slider draws a track 4 units high, radius 2, across its middle in
`slider.track`, `slider.fill` from its start to the knob, and a knob of
diameter 16 in `slider.knob` with a 1-unit `slider.knob.border`, its colors
through toolkit-demo R20's states, and the focus ring.

### Limits

| Limit | Value |
| --- | --- |
| Canvas sides | the size limit, for New and Open |
| Undo steps | 100 and 256 MiB of pixels per document (R33) |
| Kept `motion`s of a drag | 1,024 (R3) |
| Sliders | 32 per window |

### Messages

| Program | Text | Then |
| --- | --- | --- |
| image-editor | `image-editor: cannot connect to the display` | exit 1 |
| image-editor | `image-editor: cannot make the window`, when the display refuses the untitled window of a start (R17) | exit 1 |
| image-editor | `image-editor: <cause>` (`Application::LastFailure()`) | exit 1, after `Run` |

### Vendored releases

Each `get.sh` pins (source: research/libpng-zlib-releases.md):

| Bundle | Version | URL | SHA-256 | Signature | CPE |
| --- | --- | --- | --- | --- | --- |
| `org.libpng` | 1.6.59 | `https://download.sourceforge.net/libpng/libpng-1.6.59.tar.xz` | `d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389` | none: pinned by SHA-256 alone, as harfbuzz, sheenbidi and libunibreak are | `cpe:2.3:a:libpng:libpng:1.6.59:*:*:*:*:*:*:*` |
| `net.zlib` | 1.4 | `https://zlib.net/zlib-1.4.tar.xz` | `4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c` | `https://zlib.net/zlib-1.4.tar.xz.asc`, key `5ED46A6721D365587791E2AA783FCD8E58BCAFBA` from `https://madler.net/madler/pgp.html` | `cpe:2.3:a:zlib:zlib:1.4:*:*:*:*:*:*:*` |

No known CVE affects either version.

### Edition layout

Owned by uid and gid 0, with libpng's and zlib's library bundles laid out
as the other vendored libraries' are:

```text
applications/image-editor.app/                       dir 0755
applications/image-editor.app/image-editor           file 0755
applications/image-editor.app/manifest.kdl           file 0644
applications/image-editor.app/icons/                 dir 0755
applications/image-editor.app/icons/<icon>-1x.pam    file 0644
applications/image-editor.app/icons/<icon>-2x.pam    file 0644
```

`<icon>` is `image-editor` and `tool-` followed by each tool's name in
lowercase, `tool-fill` and `tool-eyedropper` included: original SVGs
holding no text, rasterized as desktop R43 says. Image Editor's tile is
the dock's second, Files first, then the others by name.

### Reference cases

| Case | Draws |
| --- | --- |
| `slider` | 240 × 120 at scales 1 and 2: at min, middle and max, hovered, pressed, focused, disabled |
| `color widgets` | wells (one active, one disabled) and a palette, at scales 1 and 2 |
| `colors window` | the picker showing `#ff8000` |
| `image editor window` | a document window at 200% with a stroke, a line, a filled ellipse and a transparent corner, scrolled across |
| `new image window`, `image editor alerts` | New Image; Damaged and Save changes |

### Smoke test

These boot 2 rows follow text-editor's, clicking by the boxes files:

| Label | Sends | Passes when |
| --- | --- | --- |
| `image-editor open` | a click on Image Editor's tile | `image-editor-untitled` within 30 seconds; `core/apps` Image Editor running, focused, 1 window |
| `image-editor draw` | a left drag across the canvas; a click on a palette swatch; a right drag | `image-editor-drawn` within 5 seconds, titled `Untitled — Edited` |
| `image-editor undo` | Super+Z, then Super+Shift+Z | `image-editor-undone` then `image-editor-drawn` within 5 seconds each |
| `image-editor hung slider` | `SIGSTOP` to Image Editor; a drag on the size slider; `SIGCONT` | before `SIGCONT`, `image-editor-slider-moved` within 5 seconds |
| `image-editor save` | Super+S, then Enter | within 5 seconds `/users/user/documents/Untitled.png` starts with the PNG signature, and its title has no ` — Edited` |
| `image-editor quit` | Super+Q | within 5 seconds its windows gone, Image Editor gone from `core/apps`, no `image-editor:` line in the kernel log |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered, as desktop Q1 says, over the new and changed C++.
- **Q2:** The audit's harnesses cover version 6 of `app` and `worker` by
  seat-helper-split Q2's rules, and a new one takes any bytes up to 1 MiB
  as a PNG file Image Editor opens (R37, R38).
- **Q3:** In a native measurement the audit runs, on a 4,096 × 4,096
  canvas: each of 200 Brush motions of size 64 is laid down and its changed
  pixels handed to the toolkit with a p95 of at most 8.0 ms; a fill of the
  whole canvas takes at most 1.0 s; an undo of Clear Canvas at most
  200 ms. Each figure is printed, and a higher one fails.
- **Q4:** desktop Q3, Q4 and Q8 hold, boot 2's with Image Editor's rows,
  and `make smoke-test` meets desktop Q5's 7 minutes.
- **Q5:** Each helper still holds at most seat-helper-split Q3's 2,000
  lines.
- **Q6:** Every new or changed file passes its guide's linters; the
  manifest, SVG and PAM files go on the scripts' `# No guide` lines.

## Constraints

- As desktop's Constraints say: C++23 on musl with `-fno-exceptions`,
  `-fno-rtti` and `std::expected`; vendored code pristine; zero legacy
  folders, with paths only from `config/paths.kdl`; incremental builds.
- A `surface` holds at most 2,048 pixels a side and a node at most 8,192
  units, while a 4,096-pixel canvas at 800% is 32,768 units: the design
  shows the canvas within those limits or changes them.
- The worker's allow-list gains no call; it opens no path.
- The color widgets are code linked into each app, as Files' `browse/`
  is, not a service.
- zlib 1.4's signature is DSA-1024 over SHA-1, which some strict verifiers
  refuse but GnuPG verifies (source: research/libpng-zlib-releases.md);
  the project verifies signatures with `gpgv` (scripts/fetch-release.sh,
  pinned in the Dockerfile). The build checks that it does; if it
  doesn't, the change log records it and the main agent brings it to the
  user.
- Icons stay PAM rasters under ADR 0002: libpng reads only the documents
  the user opens in Image Editor, never icons or other bundle data.
- NVD's dictionary has no entry for libpng 1.6.59 or zlib 1.4, and its
  matching on their CPEs returns old CVEs whose ranges end at earlier
  versions (source: research/libpng-zlib-releases.md); any Grype reports
  for them are findings under R41.

## Assumptions

- 100% shows a pixel as one unit, so the pointer, whose places are whole
  units, picks every pixel; at scale 2 a pixel is 2 × 2 device pixels.
- The pointer is the arrow over the canvas: the core has no other cursor
  shape but the I-beam.
- Shift is as the worker last heard it from its window's keys (R2); a
  change of Shift alone, without motion, redraws no shape until the next
  motion.
- Colors are opaque: the picker has no alpha, and the eyedropper ignores
  alpha, so a fully transparent pixel gives whatever R, G, B it stores.
- A document is known by device and inode, as Text Editor's, and new files
  are mode 0600.
- Save As keeps the name as typed, adding no `.png`, as Text Editor adds
  no `.txt`.
- The bundle ids follow each project's home's domain, as `org.freetype`
  does: libpng.org and zlib.net.
- `image-editor` takes row 9 of gui.md's Task sequence, before `terminal`,
  since it merges first.
- User decision (2026-12-14): the app is named Image Editor, bundle
  `org.solibre.image-editor`, not the brief's Paint and `org.solibre.paint`,
  as Paint is another's trademark.
- User decision (2026-12-14, Q1): new names are spelled American; existing
  British names stay for a later rename task.
- User decision (2026-12-14, Q2): the toolkit gains `PointerArea`,
  `Slider` and scrolling across, which Image Editor needs.
- User decision (2026-12-14, Q7): undo keeps 100 steps and 256 MiB of
  pixels per document.
- User decision (2026-12-14, Q14): libpng is pinned by SHA-256 alone.
- User decision (2026-12-14): every other recommendation of the first
  round (Q3 to Q6, Q8 to Q11) and the four assumptions put with them,
  accepted as written here.
- Unattended decision: the libpng and zlib bundles have no `docs/` (R46),
  as no other vendored library has one, though the brief asks for each new
  bundle's `docs/`; not chosen: the five pages and a `Doxyfile` for each.
- Unattended decision: Image Editor, an app, has no `Doxyfile`, as Text
  Editor has none, though the brief asks for one in each new bundle's
  docs; not chosen: a `Doxyfile` for Image Editor.
- Unattended decision: Shift with the wheel scrolls across (R6); not
  chosen: scrolling across only by a wheel's `dx` and the bar.
- Unattended decision: Save, Close Window, closing and quitting during a
  drag end it first, its change kept as an undo step (R22); not chosen:
  waiting for the release.
- Unattended decision: a drag short of memory is taken back whole and
  No memory for drawing shows, the document not closed by the failure
  (R50); not chosen: keeping what it drew so far as an undo step; taking
  it back silently.
- Unattended decision: Clear Canvas short of memory for its step's pixels
  changes nothing and No memory for clearing shows (R34); not chosen:
  clearing anyway and dropping every undo step, with or without an alert;
  reusing No memory for drawing's text.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-14 | Scope, R16 | Text Editor's document handling in scope, moved to `documents/`; Image Editor may name Text Editor's `documents/` headers | design: R35's document handling shared, not copied (unattended decision) |
| 2026-12-14 | R21, App interface, Scene nodes, Toolkit API | `set-scroll`'s `keep-center` and `ScrollView::SetKeepsCenter` | design: the app never knows the scroll offset (unattended decision) |
| 2026-12-14 | Scene nodes, Toolkit API | Node places and sizes up to 32,768 units | design: Constraints' 4,096-pixel canvas at 800% (ADR 0017) |
| 2026-12-14 | Scope, R16, R44 | Document handling moves to the internal code `src/internal/org.solibre.documents/`, not Text Editor's `documents/`; its kind map line | design-1 project-docs-reviewer 1: ADR 0015 puts code compiled into several programs in `src/internal/` |
| 2026-12-14 | Toolkit API | `ColorPicker::Of(application)` in place of `Application::Picker()` | design-1 architecture-reviewer 3: `Application` names no widget built on it (unattended decision) |
| 2026-12-14 | App interface, Toolkit API | `keep-center` is a boolean, off by default | spec-3 spec-reviewer 1: existing scroll views keep today's behavior |
| 2026-12-14 | R50, Alerts, R45, R47, Assumptions | A drag short of memory is taken back with the No memory for drawing alert, the document kept (unattended decision) | spike-1 spec-reviewer 2, bug-reviewer 3: the spec said nothing, and the spike closed the edited document |
| 2026-12-14 | App interface | `pointer`'s `x` and `y` bounded at ±1,048,576 units, a place beyond clamped | spike-1 spec-reviewer 4: the spike's schema bound it with no spec line |
| 2026-12-14 | Toolkit API | `Slider` is made by `Slider::Make`, giving the error R8 names | spike-1 spec-reviewer 10: a widget whose making can fail has a factory under `-fno-exceptions` |
| 2026-12-14 | R28 | An Ellipse with s and t in one row or column is their segment | spike-1 spec-reviewer 11: the flat ellipse was unspecified |
| 2026-12-14 | R50, R33 | A drag short of memory for its undo step's pixels is R50's; R33's case is only the history failing to keep a step already made | spec-5 spec-reviewer 1: both requirements claimed the failure |
| 2026-12-14 | R50 | At an early end (R22) taken back, the alert shows, then the action goes ahead | spec-5 spec-reviewer 2: the order was unsaid |
| 2026-12-14 | R50 | Edited used as an adjective | spec-5 spec-reviewer 3 |
| 2026-12-14 | R29 | Refers to R28's flat Ellipse | spec-5 spec-reviewer 4: R29 read alone contradicted R28 |
| 2026-12-14 | R34, R33, Alerts, Assumptions | Clear Canvas short of memory for its step changes nothing and shows the new No memory for clearing alert (unattended decision) | spike-2 spec-reviewer 2: no requirement covered the case |
| 2026-12-14 | Assumptions | R50's assumption says the failure doesn't close the document, not that it stays open | spec-6 spec-reviewer 1: "kept open" read against an early end's Close or quit |
