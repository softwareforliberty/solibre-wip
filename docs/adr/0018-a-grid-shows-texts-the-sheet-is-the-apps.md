# 18. A grid shows the texts its app gives; the sheet is the app's

Status: amended by 0038

A spreadsheet's cells need a model: inputs, formulas, values and
dependencies, kept apart from the widget that draws them. Spreadsheet
keeps that model in its own pure core, and the toolkit's `Grid`, with the
scene worker behind it, holds only each cell's shown text and kind, set by
the app (spreadsheet R25, R33). The worker can then draw, scroll and edit
any cell while the app hangs, and the toolkit's API gains no model type
before a second app needs one.

## Considered options

- **An observable model in the toolkit,** any widget able to view one: it
  changes the toolkit's API for every widget, and the worker still needs
  the shown texts to draw without the app, so the model would only add a
  layer in the app's process.
- **The worker holding inputs and values:** the display service would
  parse and evaluate formulas, which are the app's logic.

## Consequences

- Each recalculation sets only the cells whose shown text changed.
- A shared model layer (as for spreadsheet cells, later) can sit above
  `Grid` in the toolkit and feed `SetCell`, with no change to the worker.
- The worker and toolkit never know a cell's input, so a commit of a
  pending edit started by F2 tells the app to put its input before the
  typed text.
