# 43. The grid owns its cell editor

Status: amended by 0045 (the cell editor grows to its text; a right-aligned
cell's text ends at the cell's end while it fits)

Amends 0016.

Every app that edited a grid's cells made its own `TextField`, handed it to
`Grid::OpenEdit`, and kept it and the grid's formula bar in step itself.
The field kept an ordinary field's frame and padding, so in a 24-unit row
its text hung below the cell, and a grid whose app made no field (the
toolkit demo's) never opened an edit at all. Cocoa's field editor, Qt's
`QStyledItemDelegate` editor and GTK's frameless `GtkEntry` all do it the
other way. So the toolkit's `Grid` now makes and owns its **cell editor**:
a field that is the grid node's one child in the scene tree, styled as the
cell it covers, and placed over that cell by the worker (grid-cell-editor
R1 to R7). This takes the toolkit's public API (ADR 0016) from
`OpenEdit(row, column, TextField &, text)` to
`OpenEdit(row, column, EditPlace, text)`. It changes the ABI, which is
allowed now because Spreadsheet is the one caller in the tree and no ABI
has been released.

- **The look:** the cell editor has the cell's box and no border, radius
  or focus ring. Its fill is `grid.fill`, its font is `font.body`, and its
  text sits where the grid draws the cell's text, to the device pixel. The
  grid's ordinary selection outline marks the edited cell. The worker draws
  the outline over the cell editor, so the editor's fill never hides it.
- **In step:** the grid keeps its cell editor and its linked field in step
  while an edit is open (R8, R9), as both live in the app's process
  (ADR 0039). Apps no longer do it.
- **The name:** what the toolkit called the grid's "formula bar" is now its
  **linked field** in every layer below Spreadsheet (R16), as Qt's
  `QDataWidgetMapper` links outside widgets under a general name. A formula
  bar is a spreadsheet's concept, not a widget's.

ADR 0018 holds: the app still gives the text an edit opens with, and
`Grid` has no default commit.

## Considered options

- **The app supplies the field (as before):** this is what led to every
  app building one and getting its look wrong.
- **A sibling the toolkit inserts after the grid:** it takes a place in
  the app's own container, which spoils the container's gaps and child
  order, and fails under a scroll view, which holds one child.
- **`Grid` as a box holding a grid node and the field,** as `SearchField`
  is built: it adds a layout box to every grid, and moves the grid's role,
  size and enabled state off the grid node.
- **One field editor per window, as Cocoa has:** the window would own a
  part that only a grid uses, and must follow the grid in and out of the
  window.

## Consequences

- The scene's rules let a `grid` node hold one child, which must be a
  `field`: that is its cell editor. Every other child under a grid is
  still refused.
- A grid now counts as two nodes and two levels toward its window's limits.
- A pluggable editor, such as a delegate, could later replace the cell
  editor behind the same `EditPlace` call.
