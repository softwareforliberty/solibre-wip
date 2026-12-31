# 45. The cell editor grows to its text

Amends 0043's look, and 0035 for one function (`CutAtCharacter`).

ADR 0043 gave the grid's cell editor the cell's box, so text longer than
its cell scrolled inside the cell's width while it was typed. Excel,
LibreOffice Calc, Google Sheets and Qt's `QExpandingLineEdit` widen the
editor instead, so the whole entry stays readable. So while an edit is open
in it, the cell editor's box grows to the right from the cell's left edge,
to its text's width, up to the right edge of the grid's visible cell area
or of its last column, never narrower than the cell, and its text scrolls
inside it only past that edge (grid-editor-follow-ups R14, R15). The
selection outline goes around the grown box (R18). In a number or end-aligned
cell, the editor's text, like the pending and commit texts the grid draws,
ends where the grid ends that cell's text while it fits the cell, and starts
at the cell's text place once it doesn't, as Calc does (R19, R25), so a
number doesn't jump when an edit opens or commits.

The worker works out the grown box each frame from what it already has (the
editor's text, the cell's kind and the cell area), so the app interface
stays at version 12 (R21). 0043's other decisions hold.

The toolkit's public `CutAtCharacter` (R24) is one exception to ADR 0035,
which puts what apps share that isn't UI in a library of its own: the
toolkit owns editing the text of fields and grids (docs/architecture/gui.md),
and the user chose its public API for the function (user, 2026-12-31). A
later task may move it to a public text library that isn't UI.

## Considered options

- **Growing in steps of whole columns,** as Excel does: the editor's edge
  would jump past text a little longer than the cell.
- **Growing a right-aligned cell to the left:** its text would move left as
  it was typed, and the editor would cover the cells before the one being
  edited.
- **Wrapping onto more lines and growing down** past the limit, as Excel
  does: a larger change, left to a later task.
