# How-to guides

## Open a file from Files

Double click a document's row in Files, or select it and press Super+O. Text Editor
opens it in a window titled by the file's name, starting if it is stopped. A file
that a window of Text Editor holds already, by any name that leads to it, has that
window raised instead.

## Open a file from Text Editor

Pick `Open…` in the `File` menu or press Super+O. The Open window lists your home
folder and below, beginning in the folder of the document you were last in, or
`Documents`. Click a document and `Open`, or double click it, or select it and
press Enter. Double click a folder to go into it.

## Save under another name

Pick `Save As…` or press Super+Shift+S. Type the name and press Enter. A name must be
1 to 255 bytes, not `.` or `..`, with no `/` and no leading dot; until it is, `Save`
stays disabled. If the name is taken, the Replace alert asks: `Replace` writes over
that file and keeps its mode, `Cancel` brings the Save window back as it was.

## Answer an alert

| Alert | Buttons | Enter | Escape |
| --- | --- | --- | --- |
| Save changes | Don't Save, Cancel, Save | Save | Cancel |
| Replace | Cancel, Replace | Replace | Cancel |
| The others (not a file, not text, no memory, failed to open or save) | OK | OK | OK |

The close button and Super+W on an alert are Escape.

## Undo and redo

Super+Z undoes and Super+Shift+Z redoes, up to 100 steps for each window, and the
Edit menu's `Undo` and `Redo` do the same, naming the step. Letters
typed one after another with no other key and no pause of a second are one step.

## Work in many windows

`New` (Super+N) opens another untitled document, `Untitled 2` and so on. Text Editor
has no limit of its own on its windows: the display allows an app 256 windows, and
the toolkit refuses a window that would take the display past its 64 MiB of window
pixels. When a window is refused, nothing opens and the windows you have go on.

## Close a window with edits

Super+W, the close button or `Close Window` asks `Save changes to “name”?`.
`Save` saves and closes, `Don't Save` closes, `Cancel` keeps the window. If the save
doesn't finish, because you close its Save window or the write fails, the window
stays open.

## Quit with edits

Super+Q closes every Save window, Open window and alert, then asks about each edited
document in turn. `Cancel`, or a save that doesn't finish, ends the quit. A force quit
loses every edit.

## Open a very large file

A file of any size opens, since a text is held as a tree of chunks that shares the
file's own pages, and only the lines on screen are laid out. See
[the explanation](explanation.md). A file that is not UTF-8 text, or holds a NUL,
shows `isn't UTF-8 text` and opens nothing.

## If Text Editor cannot start

The line it prints in the display's messages begins `text-editor:` and says why.
