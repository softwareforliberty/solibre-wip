# Explanation

## What it is

Text Editor is a small app over the app framework's document layer. It holds no text
itself: a document's text lives in a `TextArea`, and the display's scene worker
edits it, so typing goes on while Text Editor itself is busy or even stopped.
Each document is a `TextDocument`, an `appframework::Document` that reads and writes
the text and shows it in a window holding the text area; the app framework's
`DocumentController` owns the windows, the File menu, saving, closing and
quitting, and `run_text_editor` is the few lines that start it.

The text area's edits join the document's undo stack, and the document is
edited exactly while that stack is not at its clean mark, which a save sets:
` — Edited` shows in the title after an edit that is not undone. Typing a letter
and undoing it leaves the document unedited, but typing it and deleting it again
is two steps, and leaves ` — Edited`, as it does for any Solibre document.

## A huge text

A text area's text is a persistent tree of chunks (see
[the decision record](../../../../docs/adr/0011-text-area-text-is-a-persistent-chunk-tree.md)).
A file's bytes go to the display in sealed shared memory, the first chunks point
into that memory, and the worker checks the whole text is UTF-8 without copying it.
An edit copies only the chunks it touches, and only the paragraphs on screen are
laid out, so a file of hundreds of megabytes opens in a fraction of a second and
typing in it costs what typing in a short one does. The price is that a very long
line wraps from anchors, so its lines may differ a little from a layout of the
whole paragraph.

## Reading a file

The app framework's `SystemDocumentFiles` does the reading, and Text Editor's
document (`text_document`) refuses bytes that aren't text with the app
framework's `IsText`: valid UTF-8 holding no NUL. The core of Text Editor decides what a
read of text means (`core/document_text`), and checks nothing of its own. The
reading opens without following a link and without waiting on a pipe, refuses
anything that is not a regular file, and reads into one block that it grows as
needed, so a file larger than memory is an alert, not a crash. The bytes are
decoded in place: a CR LF or lone CR becomes one line feed, and the first line
break's ending is remembered for Save.

## Saving

A save writes the text as it stood when you asked, to a new file beside the target,
and renames it over the target. A write that fails leaves the old file untouched
and the temporary one removed; there is never a half-written document. A new file
is mode 0600, as the home folder's folders are 0700; a replaced file keeps its mode.

## The Save and Open windows

They are the `FolderChooser` of the
[file-chooser library](../../../libraries/org.solibre.file-chooser/docs/README.md), which
Files and Spreadsheet use too, so a folder looks the same in all three. The windows reach only the home
folder and below.

They also show the folders pinned in Files' sidebar after the places, a path bar
above the list and Files' sort, without the Trash place or the Modified column. The
pinned folders are not stored by Text Editor: they come from the
[pinned-places service](../../../services/org.solibre.pinned-places/docs/README.md)
through its client library, which Files uses too, so a folder pinned in Files shows in
both apps' windows, and an open Save or Open window follows each change live. Text
Editor opens only its own app id's configs and never waits for the service.

## What it leaves out

The clipboard (cut, copy and paste) comes in a task of its own, as do find and replace, line numbers, printing, autosave, reloading a file changed on
disk, other encodings and syntax colouring. Super+A does select all, since it needs
no clipboard.
