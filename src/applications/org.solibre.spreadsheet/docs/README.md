# Spreadsheet

For its users. Spreadsheet is a small spreadsheet: a sheet of 1,000 rows by 26
columns in which you enter numbers and text and write formulas that
recalculate as you type. It starts from its tile in the dock with an empty
`Untitled` window, and it opens any `.csv` file you double click in Files.

It keeps one document to a window and saves a file whole, as Text Editor does.
Its files are CSV, so a sheet opens in other programs, and a formula is saved
as its text (`=SUM(A1:A3)`) so it still works when you open the file again.

It has no clipboard, no selecting of ranges, no number formats and no more
than one sheet yet.

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | enter numbers, write a sum, save the sheet and open it again, step by step |
| [How-to guides](how-to.md) | edit a cell, clear one, undo, open a CSV from Files, quit with edits |
| [Reference](reference.md) | look up the formula grammar, the value rules, the errors, the keys and the limits |
| [Explanation](explanation.md) | understand why the sheet lives in the app, how a change recalculates, and what it leaves out |

## Also

- [The spec](../../../../docs/specs/spreadsheet/spec.md) says exactly what
  Spreadsheet does, and [the design](../../../../docs/specs/spreadsheet/design.md)
  how it is built.
- [The file-chooser library's docs](../../../libraries/org.solibre.file-chooser/docs/README.md)
  cover the list its Save and Open windows show, [the toolkit's](../../../libraries/org.solibre.toolkit/docs/README.md)
  the `Grid` it is built on, and [the app framework's](../../../libraries/org.solibre.app-framework/docs/README.md)
  the document layer that gives it its File and Edit menus, its alerts and its
  Save and Open flow.
- [The docs index](../../../../docs/README.md) links the docs of every
  component.
