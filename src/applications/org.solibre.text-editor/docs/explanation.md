# Explanation

## What it is

Text Editor is a small app over the toolkit. It holds no text itself: a document's
text lives in a `TextArea`, and the display's scene worker edits it, so typing goes
on while Text Editor itself is busy or even stopped. Text Editor hears of each edit
afterwards, compares the text with the text last saved, and puts ` — Edited` in the
title when they differ. Typing a letter and deleting it again leaves the document
unedited.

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

The core of Text Editor decides what a read means; a small system layer does the
reading. It opens without following a link and without waiting on a pipe, refuses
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

They show Files' list of folders, from Files' `browse/` library, so a folder looks
the same in both. The windows reach only the home folder and below.

They also show the folders pinned in Files' sidebar after the places, a path bar
above the list and Files' sort, without the Trash place or the Modified column. The
pinned folders are not stored by Text Editor: it reads the `sidebar` config of
`org.solibre.files` (config-service R43), the same config Files writes, so a folder
pinned in Files shows in both apps' windows. The library doesn't yet enforce one
app's configs per app (config-service R43); when it does, Text Editor must be
granted this config, or the pins moved to a shared app id, or it loses the pins.

## What it leaves out

The clipboard (cut, copy and paste) and an Edit menu come in a task of their own, as
do find and replace, line numbers, printing, autosave, reloading a file changed on
disk, other encodings and syntax colouring. Super+A does select all, since it needs
no clipboard.
