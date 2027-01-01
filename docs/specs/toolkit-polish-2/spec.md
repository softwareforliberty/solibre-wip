# Spec: toolkit-polish-2

## Summary

This task does four follow-ups to toolkit-polish, chosen to stay clear of the
file-tracking task that runs beside it. App developers get docs and tests
showing that a full-width status bar's width comes from where the app adds
it. The demo's status bar samples stop changing size while a message shows. A
disabled switch shows whether it is on, and the dark theme's disabled fills
can be seen. The focus ring setting's rollback gets a test. The brief's fifth
part, bounded message timers, is deferred until file-tracking merges. The
brief is `.vibes/ideas/toolkit-polish-2-vibe.md`.

## Scope

**In scope:**

- Status bar placement: toolkit docs and tests (R1 to R4).
- A message never changes the size of other widgets, and the demo's samples
  keep their size (R5, R6).
- Disabled colors in the shipped theme, measured against what they are
  drawn on (R7 to R12).
- A test for `WidgetNode::SetFocusRing`'s rollback (R16, R17).

**Out of scope:**

- A style flag or any other API for a status bar's width: the app picks the
  width by where it adds the bar.
- Thickening a window's bottom border, as AppKit's
  `NSWindow.setContentBorderThickness` does. The user rejected it; no doc,
  code or test may use or suggest it.
- Drawing code in the display worker, and any new color role.
- Bounded status bar message timers (R13 to R15), deferred until
  file-tracking merges.
- Moving the pop-up menu's checked state, the form-row widget, Image Editor,
  app-framework's deferred findings and toolkit-showcase's base failures.
  They wait until file-tracking merges.

## Definitions

- **Backdrop:** the color a part is drawn on. For a control's fill or track
  it is `win-bg`, the window's own background. For a switch's knob it is the
  switch's track in the same state.
- **Contrast:** the WCAG 2.2 contrast ratio of two opaque colors, from their
  relative luminance, written as `n : 1`. A color with alpha is first
  composited over its backdrop.
- **Disabled fill:** a role whose name ends in `.disabled` and holds a fill
  or a track: `button.fill.disabled`, `button.destructive.fill.disabled`,
  `field.fill.disabled`, `text-area.fill.disabled`, `grid.fill.disabled`,
  `choice.fill.disabled`, `choice.fill.on.disabled`,
  `switch.track.disabled`, `switch.track.on.disabled` and
  `switch.knob.disabled`.
- **Shape fill:** a disabled fill that is the only thing showing the
  control's shape, because the control draws no border in that state:
  `button.fill.disabled`, `button.destructive.fill.disabled`,
  `switch.track.disabled` and `switch.track.on.disabled`. The other disabled
  fills have a border that shows the shape: `field.fill.disabled`,
  `text-area.fill.disabled` and `grid.fill.disabled` keep `field.border`
  (`src/libraries/org.solibre.toolkit/core/looks.cc:141`), and
  `choice.fill.disabled` and `choice.fill.on.disabled` keep
  `choice.border.disabled`. `switch.knob.disabled` is measured against its
  track (R9).
  Now: canvas-slider R19: `slider.track.disabled` and `slider.fill.disabled`
  have no border either, so they are shape fills too.
  Now: slider-follow-ups R24: the slider's three disabled tick mark colors are
  held to a shape fill's contrast too.
- **Split view and content pane:** as the glossary defines them. The
  toolkit's `SplitView` places the widget given to `SetContent` in the
  content pane.

## Requirements

### Status bar placement

- **R1:** The toolkit's how-to (`docs/how-to.md`, "Add a status bar") says
  that a bar of the full-width style is as wide as the widget it ends, and
  shows, each with a short code example, the two placements:
  - **Beside a sidebar:** the bar is added as the last child of the split
    view's content pane (the widget `SplitView::SetContent` places there), so it spans the content pane and the
    sidebar pane runs the window's full height beside it. Files does this.
  - **Across the window:** the bar is added to the window's own column after
    the split view, or after the content when there is no split view, so it
    spans the whole window, under the sidebar pane too. Spreadsheet does
    this.

  It names no other way, and adds no flag for it. What it says of a short
  bar stays as toolkit-polish R27 has it.
- **R2:** The toolkit's reference row for `StatusBar` (`docs/reference.md`)
  says in one clause that a full-width bar's width is that of the widget it
  ends, pointing to R1's how-to section.
- **R3:** A bar of the full-width style added to a window's column after a
  split view has the window content's full width: its leading edge is the
  window content's leading edge, and it lies below both panes. Acceptance:
  in a 640-unit-wide window whose split view gives the sidebar pane 200
  units, the bar's frame is x 0, width 640, and its top is at or below the
  bottom of both panes.
- **R4:** A bar of the full-width style added as the last child of a split
  view's content pane has the content pane's width and leading edge, and the
  sidebar pane keeps its full height. Acceptance: in the same window, the
  bar's x is the content pane's x (200 plus the divider's width), its width
  is the content pane's, its frame lies within the content pane, and the
  sidebar pane's height equals the window content's height.

If R3 or R4 fails today, the build fixes the toolkit so it passes. Files and
Spreadsheet keep their placements.

### Messages change no other widget's size

- **R5:** Showing a message on a status bar of either style, and its ending
  by `ClearMessage`, a later message or its duration, changes the position
  and size of no widget outside the bar. A full-width bar keeps its own
  frame too (toolkit-polish R32); a short bar still takes no room
  (toolkit-polish R27). A full-width bar asks for no width of its own, so
  its parent gives it the width; its widgets never widen a content-sized
  parent.
- **R6:** On the demo's window parts page, pressing the "Show message"
  link leaves every sample frame on the page at the width and height it
  had before, while the message shows and after it ends.

### Disabled colors

- **R7:** A disabled switch that is on draws its track in a faded accent: an
  opaque mix of the variant's `accent` and `win-bg`, given by a new token
  `accent-disabled` in each variant, which `switch.track.on.disabled` names.
  Its contrast against `win-bg` is at least 1.4 : 1 and less than
  `accent`'s. Its largest RGB channel exceeds its smallest by at least 48 (of
  255), so it reads as a color, not a gray.
- **R8:** A disabled switch that is off draws its track in a faded line
  color: an opaque gray given by a new token `line-disabled` in each variant,
  which `switch.track.disabled` names. Its contrast against `win-bg` is at
  least 1.4 : 1 and less than `line`'s, so it reads fainter than an enabled
  off track.
- **R9:** A disabled switch's knob has a contrast of at least 1.4 : 1
  against its disabled track, on and off, in both variants.
- **R10:** Every shape fill other than the switch tracks has a contrast of at
  least 1.4 : 1 against its backdrop, in both variants. A disabled fill that
  is not a shape fill has no target, since its control's border shows its
  shape; that border's color has a contrast of at least 1.4 : 1 against
  `win-bg`.
- **R11:** Beyond R7's and R8's new tokens and their two roles, which change
  both variants, a value changes only where it fails R9 or R10. Every other
  token and role keeps its value, in both variants. The text colors keep
  toolkit-polish R11's targets: `ink-disabled` stays at least 3 : 1 against
  `panel`.
- **R12:** A test reads the shipped theme and checks R7 to R10 for both
  variants, failing with the role, variant, color pair and contrast of any
  pair that misses.
  Now: canvas-slider R19: the test also checks that `slider.track.disabled`
  and `slider.fill.disabled` each have at least 1.4 : 1 against `win-bg`, in
  both variants.
  Now: slider-follow-ups R24: it checks the same of `slider.tick.disabled`,
  `slider.tick.medium.disabled` and `slider.tick.faint.disabled`.

This replaces two sentences of `docs/specs/toolkit-polish/spec.md`: R8's
"Its track and knob draw as today's disabled switch does", for the track,
and R11's "the `disabled` token keeps … the switch tracks". The switch
tracks now have colors of their own. The buttons keep the `disabled` token
unless R10 needs otherwise. Each of those two requirements gains a line
"Now: toolkit-polish-2 R7, R8", as toolkit-parts R20 does for a later
change.

### Bounded message timers

- **R13:** Removed: deferred by the user on 2026-12-26 until file-tracking
  merges, because a true bound needs a timer cancel in `application.cc`,
  which file-tracking also changes.
  Now: status-bar-timer-cancel R4.
- **R14:** Removed: deferred with R13.
  Now: status-bar-timer-cancel R5, R6.
- **R15:** Removed: deferred with R13.
  Now: status-bar-timer-cancel R7, R8.

### Focus ring rollback

- **R16:** When `WidgetNode::SetFocusRing` sets a ring on a widget whose
  nodes number more than one and an edit fails after at least one node was
  changed, every node changed is put back to the setting it had, the call
  gives the edit's error, and `HasFocusRing()` gives the setting from before
  the call.
- **R17:** A test makes such an edit fail part way and checks R16. It fails
  when the rollback is removed. What makes the edit fail lives in test
  support, unless it can't, in which case the build adds the least toolkit
  code that lets a test refuse one edit, used by no product code.

## Interfaces

- **Theme tokens:** `accent-disabled` and `line-disabled`, one value each in
  the light and dark variants of
  `src/services/org.solibre.display/themes/solibre.kdl`.
- **Theme roles:** `switch.track.on.disabled` names `accent-disabled`, and
  `switch.track.disabled` names `line-disabled`. No role is added or
  removed.
- No public toolkit API changes.

## Quality requirements

- **Q1:** Every contrast pair R7 to R10 name, in both variants, is recorded
  before and after the change in the run's measured file, with the values
  the R12 test computes.

## Constraints

- **Languages and checks:** C++23 under the gate's checks (guides
  languages/C++ and build/Make); the theme is KDL, under the gate's existing
  rules for it.
- **Code it touches:**
  - **Docs:** `src/libraries/org.solibre.toolkit/docs/how-to.md` ("Add a
    status bar", line 214 on) and `docs/reference.md`'s `StatusBar` row
    (line 39). The display service's
    `src/services/org.solibre.display/docs/reference.md`: it names
    `accent-disabled` and `line-disabled` for the two switch track roles,
    shows any role R10 remaps, and calls `ink-disabled` the one shared
    disabled color for text, no longer the only disabled color. The "Now:"
    lines in `docs/specs/toolkit-polish/spec.md` R8 and R11.
  - **Toolkit:** `api/status_bar.cc` and its tests; the split view and
    status bar tests; `core/widget_node.cc` around `SetFocusRing` (line 58)
    and its tests, or test support.
  - **Demo:** `src/applications/org.solibre.demo/pages/window_parts_page.cc`
    and its tests.
  - **Theme:** `src/services/org.solibre.display/themes/solibre.kdl` and the
    theme tests in `src/services/org.solibre.display/tests/drawing/`.
- **Keep clear of file-tracking** (branch `vibe/file-tracking`; the brief's
  list is the full one):
  - **Never change:** `org.solibre.app-framework`,
    `org.solibre.file-operations` and `org.solibre.undo`; the toolkit's
    `application.h`, `api/application.cc`, `text_area.*`,
    `core/dispatch.cc`, `core/events.h` and `core/widget_node.h`; the display
    worker's `window_scene.*` and `field_editor.h`; Spreadsheet's and Text
    Editor's documents and windows; `GLOSSARY.md`,
    `docs/architecture/gui.md`, the `Makefile`, `scripts/on-commit/` and
    `scripts/breaches/`.
  - **Change only away from its lines:** `core/widget_node.cc` (it changes
    around line 201), `docs/how-to.md` (line 192) and `docs/reference.md`
    (the `TextArea` row, line 18).
  - **Decision records:** none expected. Any new one starts at 0042.
- **Spelling:** American, as the project's rule says.

## Assumptions

- **The 1.4 : 1 target** for disabled shapes: WCAG 2.2 exempts inactive
  user interface components from its contrast criteria (SC 1.4.3 and
  1.4.11), so the spec sets its own. The light variant's switch track
  passes today at 1.47 : 1, and the dark one fails at 1.22 : 1, so the
  target by itself forces no change to light. R7's and R8's state colors
  change both variants, by the user's decision. Dark `line` is 1.49 : 1
  against `win-bg`, so R8's range there is narrow, 1.40 to 1.49.
- **"Full-width" in the glossary:** its "a row across the whole bottom"
  means the bottom of the widget the bar ends. The glossary entry is left
  as it is until file-tracking merges, since that task changes
  `GLOSSARY.md`.
- **Opaque tokens** for the faded colors, not alpha, so their contrast is
  the same over any backdrop and the test needs no compositing.
- **The demo's frames:** the cause is unknown. R5 states the rule at the
  toolkit level so a fix in either the demo or the bar is covered.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-26 | Definitions, R1 | The content pane is the widget `SplitView::SetContent` places, not `Main()`. | `Main()` is the file chooser's `FolderView`; SplitView has no such API. |
| 2026-12-26 | R6 | "Show message" link, not "either button". | The page has one "Show message" link, on the small full-width sample. |
| 2026-12-26 | R5 | Test list: the test's full-width bar holds widgets, and a message is replaced by a later one. | A bar holding widgets hid its row for a message, so its parent's content width changed, which a bar without widgets does not show. |
| 2026-12-26 | R5 | A full-width bar asks for no width of its own; its parent gives it the width. | The lane that keeps a message from resizing neighbors also stops the bar's widgets widening a content-sized parent; a reader could take the clipping for a bug. |
| 2026-12-30 | R13 to R15 | Each removed requirement gets a `Now:` line: R13 to status-bar-timer-cancel R4, R14 to R5 and R6, R15 to R7 and R8. | The deferred timer bound is now specified and built by status-bar-timer-cancel. |
| 2026-12-31 | Definitions (Shape fill), R12 | `Now: canvas-slider R19` lines: the slider's disabled track and fill are shape fills, and the contrast test checks them | canvas-slider R33, entry 7.7 |
| 2027-01-01 | Definitions (Shape fill), R12 | `Now: slider-follow-ups R24` lines: the contrast test checks the disabled tick mark colors too | slider-follow-ups R26 |
