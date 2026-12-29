# Reference

## Windows

| Window | Size | Title | Holds |
| --- | --- | --- | --- |
| Document | 640 × 480, least 320 × 200, resizable | the file's display name, or `Untitled`, `Untitled 2` and up; ` — Edited` while edited | a text area that fills it, with its focus ring off (its caret shows focus), above a full-width, small status bar 22 units high with its edge line, holding `Ln <line>, Col <column>` of the caret, `<n> lines`, `<n> selected` while there is a selection, a growing gap and `UTF-8 · <ending>` (`LF`, `CRLF` or `CR`; `LF` for an untitled document). Numbers are written with no grouping |
| Save | 600 × 440, fixed | `Save` | `Save as:` and a name field, Files' sidebar and list, `Cancel` and `Save` |
| Open | 600 × 440, fixed | `Open` | Files' sidebar and list, `Cancel` and `Open` |
| Alert | 420 × 160, fixed | `Text Editor` | the text, then the buttons, the last the default |

A Save window belongs to one document window, at most one at a time; the Open window
is one for Text Editor. Asking for one that is shown raises it.

## The File menu

| Item | Key | Acts on |
| --- | --- | --- |
| New | Super+N | opens an untitled document |
| Open… | Super+O | the Open window |
| Open Recent | none | a submenu of the recent documents, newest first, then `Clear Menu`; a pick opens that file |
| Close Window | Super+W | the document window that last had the focus |
| Save | Super+S | the same; an untitled document acts as Save As |
| Save As… | Super+Shift+S | the same |

Close Window, Save and Save As are disabled while no document window has had the
focus.

## The Edit menu

| Item | Key | Does |
| --- | --- | --- |
| Undo | Super+Z | undoes the last step of the document that last had the focus; `Undo <step>` names it |
| Redo | Super+Shift+Z | redoes it |

Both are disabled while there is no step to undo or redo.

## The View menu

| Item | Does |
| --- | --- |
| Status Bar | checkable, checked while the document windows' status bars are shown; picking it shows or hides the bar of every open document window, and windows opened later follow it |

Each launch starts with the bars shown and the item checked.

## Keys

| Key | Does |
| --- | --- |
| Left, Right | one character back, forward |
| Alt+Left, Alt+Right | one word back, forward |
| Home, End; Super+Left, Super+Right | to the start, the end of the line |
| Super+Up, Super+Down | to the start, the end of the text |
| Up, Down; Page Up, Page Down | by a line; by a page |
| BackSpace, Delete | one character back, forward, or the selection |
| Alt+BackSpace, Alt+Delete | one word back, forward |
| Super+A | selects everything |
| Super+Z, Super+Shift+Z | undo, redo |
| Shift with a move | extends the selection |
| Tab | inserts a tab |

A press puts the caret there, two presses select a word and three a paragraph.

## Alerts

| Alert | Text |
| --- | --- |
| Not a file | `“<name>” can't be opened because it isn't a file.` |
| No memory | `“<name>” can't be opened because there isn't enough memory.` |
| Not text | `“<name>” can't be opened because it isn't UTF-8 text.` |
| Open failed | `“<name>” can't be opened: <reason>` |
| Save failed | `“<name>” couldn't be saved: <reason>` |
| Replace | `“<name>” already exists. Replace it?` |
| Save changes | `Save changes to “<name>”?` |

## Files

- A file opens following no symbolic link in its last segment and never waits on a
  pipe; a link, a folder, a pipe and a device are not files.
- Line breaks read as CR LF, a lone CR or LF, and Save writes the ending of the
  file's first line break (LF for a new file).
- Save writes a new file beside the target, `.<name>.` and six characters, flushes
  it and renames it over the target, keeping the target's mode, or mode 0600 for a
  new file.

## Limits

| Limit | Value |
| --- | --- |
| A text | none but memory |
| Text areas in a window | 4 |
| Undo steps | 100 for each window, kept by the worker's text history |
| Windows | the display's 256, and its 64 MiB of window pixels |

## Messages

| Text | Then |
| --- | --- |
| `text-editor: cannot connect to the display` | exit 1 |
| `text-editor: cannot make the window`, the untitled window refused at a start that opens no document | exit 1 |
| `text-editor: <cause>` | exit 1, after the loop ends |
