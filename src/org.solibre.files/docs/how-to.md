# How-to guides

## Open a folder with the keyboard

Press Down to select the first row, or Up for the last; Up and Down move one row
and stop at the ends. Press Enter to open the selected folder in the same window.

## Open a text file

Double click a document's row, or select it and press Enter. Files asks the system to
open it, and Text Editor opens it in a window of its own; if Text Editor is not running,
it starts. A name that is not valid UTF-8, a link and anything that is not a document
open nothing. What happens next is Text Editor's, which has
[docs of its own](../../org.solibre.text-editor/docs/README.md).

## Go back to where you were

Click `‹` for Back and `›` for Forward. Each window has its own history, and a
folder you open after going back drops the folders that were ahead of it.

## Open another window

Pick `New Window` in the `File` menu, press Super+N, or click Files' tile when it
has no window. Files has no limit of its own on its windows: the display allows an
app 256 windows, and the toolkit refuses a window that would take the display past
its 64 MiB of window pixels. When a window is refused, nothing opens and the
windows you have go on as before.

## Read the size column

A file shows its size in bytes below 1,000 (`1 byte`, `512 bytes`) and else as `1.5 KB`,
`2.0 MB` and so on, one decimal in powers of a thousand. A folder shows `Folder` and
`—`, a symbolic link shows `Link`, which Files never follows, and anything else shows
`Other`.

## Understand the messages

| In the list | Means |
| --- | --- |
| `This folder is empty` | the folder holds nothing, or only names starting with `.`, which Files leaves out |
| `This folder can't be opened: <reason>` | the system refused to list it, for the reason it gave |
| `More items not shown` | the folder has over 10,000 entries and Files shows the first 10,000 |

If Files cannot start, the line it prints in the display's messages begins `files:`
and says why.

## Resize a window

Drag its edge. A Files window is 720 by 480 units to begin with and no smaller than
480 by 320.
