# 39. Text editing and its undo steps live in the app; the worker draws

Amends 0018 and 0034.

0025, and 0034 after it, kept a field's and text area's editing and text
history in the scene worker, so a hung app's fields kept typing; the
history stood in the app's undo stack as Typing steps, and 0018 let the
worker edit, select and move between a grid's cells while the app hung.
The user decided on 2026-12-25 that a document's model, its editing and
all its undo steps live in the app, as macOS's text views and tables work
in the app's process, so keys and Undo meet in one order on the app's loop
and a reload (file-tracking R15) keeps the typing beneath it undoable. That
replaces 0034's paragraph "Text history stays in the worker…", the 0025
consequences it carried about Typing steps, and 0018's "draw, scroll and
edit any cell while the app hangs", which now reads "draw and scroll":

The toolkit holds each field's and text area's text, caret and selection,
and each grid's selection, pending edit and open edit; it applies each key
and press, and keeps the undo steps. A field or text area kept out of
every stack has a stack of its own in the app. The worker draws what the
toolkit sends: it keeps a copy of each text to draw and scroll, takes each
change as a range and its replacement, draws carets and selections, and
forwards keys and presses with their event times. It edits nothing and
keeps no state of its own but what drawing needs: scroll places, the
caret's blink, hover and pressed looks, each how something looks, none
changing what the app holds. Press counts (double and triple presses) are
the toolkit's, from the presses' event times; the worker sends each press
with a count of 1.
Keyboard focus also stays in the worker for now.

The toolkit places the caret with the same layout code the worker draws
with, over the theme's font files the worker passes it and the size the
worker reports, so Up, Down, a press and wrapping agree with what is
drawn. Each side lays out only the paragraphs it needs (text-editor
R45) and estimates the heights of the rest, so the two agree per
paragraph, not in whole-text coordinates: every position crossing
between them is a paragraph's starting byte offset and a place within
that paragraph.

This is 0025's rejected option "Text history in the app", now chosen and
widened to editing and the grid's selection. Its costs: each key is drawn
only once the app has handled it, and a hung app's fields, areas and grids
take no typing and move no selection until it answers; their keys wait for
it, in order, up to 1,024.

## Considered options

- **Editing in the worker, undo steps in the app** (this task's first
  design): the worker reports each edit with what reverses it and the app
  undoes by sending replaces checked against the text the worker will
  hold; typing and an Undo then race across two processes, needing
  serials, stale refusals and held keys.
- **The grid's selection left in the worker:** a hung Spreadsheet could
  still move between cells, but the worker would keep state the app
  depends on, the race this record removes.
- **The worker reporting layout back:** each Up, Down or press would wait
  on a round trip for glyph positions, and the protocol would carry
  layouts.
- **The app laying out and sending placed lines to draw:** a hung app's
  area couldn't scroll to text it hadn't sent, and a scroll would wait on
  the app.

## Consequences

- The toolkit links the text libraries the worker uses (FreeType,
  HarfBuzz, libunibreak, SheenBidi) and the display's layout code; an app
  maps the theme's font files read-only and never draws a glyph.
- Typing steps are the toolkit's own, merged by the keys' event times;
  the protocol loses `edited`, `area-edited`, `submitted`, `grid-event`,
  `undo-text`, `text-break`, `text-step`, `undo-asked`, the worker's edit
  serials, every `seen`, and the stale refusal.
- A worker that can't hold an area's text refuses the change; the toolkit
  puts the area back to the worker's text and drops the steps made since.
- A text area's own limit of 100 steps goes for one that joins a stack;
  setting a text area's text leaves its steps on the stack, so an Undo
  Reload finds them applicable again; setting a field's text drops its
  steps, as before.
- Input methods and the clipboard, when they come, are the app's, as
  macOS's are.
- ADR 0019's decision stands, but its reason "only the scene worker has
  fonts" no longer holds: a number is fitted in the worker because the
  worker draws at its own scale with no round trip to the app.
