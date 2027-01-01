# How-to guides

## Open a folder or a document

Double click its row, or select it and press Super+O (`Open` in the `File` menu). A
folder opens in the same window. A document is sent to the system, and the app for
its format opens it in a window of its own, starting if it is not running:
[Spreadsheet](../../org.solibre.spreadsheet/docs/README.md) for a name ending in
`.csv`, [Text Editor](../../org.solibre.text-editor/docs/README.md) for any other.
A name that is not valid UTF-8, a link and anything that is not a document open
nothing. Enter does not open: it renames.

## Select by keyboard

Down selects the first row, Up the last; Up and Down move one row, Home and End go
to the first and last, and Page Up and Page Down move a page. Typing a name's
start selects the first row that begins with it, until a second passes without a
key.

## Rename

Select the entry and press F2 or Enter, pick `Rename`, or click the selected row
once more and wait half a second. A field holds the name: type the new one and press
Enter. A name that breaks a rule shows why in the status bar and Enter does nothing
until it is fixed. Escape, or clicking elsewhere, cancels. The home folder's
places, the Trash's entries, and the folders `/`, `/users` and your home folder
can't be renamed. In a folder you can't write to, Rename is disabled, and F2,
Enter and the slow click do nothing.

## Make a folder or a copy

`New Folder` (Super+Shift+N) makes `untitled folder` in the shown folder and puts
its name in a field. `Duplicate` (Super+D) copies the selected entry as `<name>
copy` in the same folder, up to 64 MB or 1,000 entries.

## Move to the Trash, put back and empty

Super+Backspace, or `Move to Trash`, moves the selected entry to the Trash. In the
Trash, `Put Back` returns an entry to where it came from, unless that folder is
gone or its name is taken. Any writable folder's entries can go to the Trash, but
an entry on another file system than your home folder can't: the move fails and
nothing is copied. `Empty Trash…` asks, then deletes every entry in the
Trash for good.

## Undo

The `Edit` menu's `Undo …` (Super+Z) reverses the last New Folder, Rename, Move to
Trash or Duplicate, as long as the folders are as the operation left them. Only
one step is kept, for all of Files' windows.

## Pin a folder

Select a folder (or none, for the shown folder) and pick `Add to Sidebar`. The
folder can be anywhere in the file system. It joins the sidebar after the places,
in every window and after a restart. `Remove from
Sidebar` unpins it. Sixteen can be pinned.

## Go to a folder by its path

Super+Shift+G (`Go to Folder…`) puts a field in the path bar's place holding the
shown folder as `~` or `~/documents` at or below your home folder, and as its
absolute path elsewhere, such as `/system/current`. Type `~`, `~/<path>` or an
absolute path and press Enter. Text that isn't such a path shows `Type a path that
starts with / or ~`, and a path that isn't a folder shows `There's no folder at
<path>`; the field stays open. Escape closes it.

## Filter, sort and show hidden entries

Super+F, or the filter field, narrows the rows to the names that contain what you
type, without regard to case; Escape clears it. Click a column header to sort by it
and again to reverse. `Show Hidden Files` in the `View` menu shows the entries whose
names begin with `.` in that window, and carries a check mark while they show;
pick it again to leave them out.

## See what something is

`Properties` (Super+I) opens a small window for the selected entry, or the shown
folder, with its kind, size, place and dates. Closing it, or Escape, shuts it.

## Go back to where you were

Click `‹` for Back and `›` for Forward, or press Super+Left and Super+Right.
Super+Up, or `Enclosing Folder` in the `Go` menu, shows the folder that holds the
shown one and selects the folder you came from; it does nothing at `/` or in the Trash. Each
window has its own history, and a folder you open after going back drops the folders
that were ahead of it.

## Open another window

Pick `New Window` in the `File` menu, press Super+N, or click Files' tile when it
has no window. Files has no limit of its own on its windows: the display allows an
app 256 windows, and the toolkit refuses a window that would take the display past
its 64 MiB of window pixels. When a window is refused, nothing opens and the
windows you have go on as before.

## Understand the messages

| In the list or status bar | Means |
| --- | --- |
| `This folder is empty` | the folder holds nothing, or only hidden names |
| `The Trash is empty` | nothing is in the Trash |
| `No items match` | the filter matches no row |
| `This folder can't be opened: <reason>` | the system refused to list it, for the reason it gave, as for a system folder you may not read |
| `More items not shown` | the folder has over 10,000 entries and Files shows the first 10,000 |
| `Couldn't <verb> <name>: <reason>` | an operation failed and changed nothing |
| `<name> is already taken`, `A name can't contain /` | the rename rules |

If Files cannot start, the line it prints in the display's messages begins `files:`
and says why. A line `files: turn <n> ms` means an action took 100 ms or more.

## Resize a window

Drag its edge. A Files window is 800 by 480 units to begin with and no smaller than
600 by 320.
