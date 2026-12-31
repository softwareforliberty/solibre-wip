# Explanation

## The sheet lives in the app

The grid you scroll and click is drawn by the display's scene worker, which
knows only each cell's shown text. Spreadsheet keeps what a cell holds, its
formula and its value in a pure core, and tells the grid the texts that
changed. That is why scrolling, selecting and typing go on while Spreadsheet
is busy: the worker answers them, and keeps the text you type until the app
catches up.

The field you type in over a cell is the grid's own cell editor, which the
toolkit makes and styles as the cell, so Spreadsheet makes no edit field; it
grows right with a long formula, up to the edge of the cell area. The
formula bar is the grid's linked field: Spreadsheet links it with
`SetLinkedField`, and the grid keeps it and the cell editor showing the same
text while you edit. While no edit is open, Spreadsheet sets the bar to the
selected cell's input.

## How a change recalculates

Each formula records the cells it reads. When you commit a cell, Spreadsheet
finds the formulas that read it, then those that read them, and evaluates each
once after the cells it depends on. A cycle is found in the same walk, and
every cell in it shows `#CYCLE!`. Nothing recurses once per cell, so a chain
of thousands of cells is fine.

## Memory

A change builds its new cell and every recalculated value aside and swaps them
in. If the memory runs out partway, nothing changed, and the edit you were
making reopens with your text.

## What it leaves out

The clipboard, ranges you select, filling down, inserting rows, `$`
references, number formats and more than one sheet. The spec lists them.

## What the toolkit gives it

Spreadsheet is an `appframework::Document` like Text Editor: the app framework's document layer
owns its windows, File and Edit menus, saving, closing and quitting, and its own
undo stack holds a step for each commit or clear, so Undo and Redo take no memory
(a step is kept in the memory port before the sheet changes). The Save and Open
windows are the
[file-chooser library's](../../../libraries/org.solibre.file-chooser/docs/README.md) `FolderChooser`, with its path bar and list keys, and the run
and the window's creation are the toolkit's `RunApplication` and
`ShowDocumentWindow`.
