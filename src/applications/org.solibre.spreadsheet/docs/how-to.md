# How-to guides

## Edit a cell

- Select it and type: what you type replaces its contents.
- Press F2, double click it, or click the formula bar to edit what it holds.
- Enter commits the edit and moves down. Escape cancels it. Tab and Shift+Tab
  commit and move right and left; Up and Down commit and move.

## Clear a cell

Select it and press BackSpace or Delete.

## Undo and redo

`Edit` then `Undo` (Super+Z) and `Redo` (Super+Shift+Z). Each commit or clear
is one step; the last 100 are kept for each window. While you are editing a
cell, Super+Z undoes inside the cell instead.

## Open a CSV file

Double click a `.csv` file in Files. Other files open in Text Editor.
Reading a file that has more than 1,000 rows, more than 26 columns or a cell
over 1,024 bytes shows an alert and opens nothing.

## Find a formula's mistake

A cell showing `#NAME?` names something that isn't a cell or a function, and
`#REF!` a cell outside `A1:Z1000`. `#CYCLE!` marks cells that depend on
themselves. The [reference](reference.md) lists every error.

## Save and quit with edits

Save, Save As, close and quit work as they do in Text Editor, and commit an
edit that is still open before they save or ask.
