# Explanation

## What Files is for

Solibre has one built-in user with no login, and a home folder with seven folders
in it. Files is how you see it. It is deliberately simple: a plain list of a
folder, a sidebar of places and a history. It is also the first real app on the
desktop, so it exercises what the desktop gives an app: a manifest and an icon in
its bundle, a `File` menu declared through the toolkit, Super shortcuts,
`reopen`, many windows in one process and icons drawn from the build's rasters.

## One process, many windows

Files is app-centric like every app here: one process, and each window is a
view onto its own folder with its own history. Closing the last window leaves Files
running in the dock; `reopen`, which the dock's tile sends, opens a new window on the
home folder. Files sets no limit of its own on windows. The display allows an app
connection 256, and the toolkit refuses a window that would pass the display's 64 MiB
of window pixels, so a refused window only means nothing opens: the windows that
exist, and Files, carry on. (The user chose this over a count limit of Files' own.)

## Why Files reaches everything

Files shows the whole file system, from Computer (`/`) down, and starts at your
home folder. It sets no boundary of its own: what it can read is what its
identity's permissions allow, so a folder the `app` identity may not open shows
`This folder can't be opened: Permission denied`, and a folder it may not write
to has New Folder, Rename, Duplicate and Move to Trash disabled. Copying or moving
between folders is left for later tasks. The Save and Open windows of Text Editor
and Spreadsheet keep to the home folder. Opening a document is the app's: Files
sends the document's path to the system, which finds the app that opens its
format, Spreadsheet for a path ending in `.csv` and Text Editor for any other.

The Trash is one folder in your home folder and entries reach it by a move, never a
copy. An entry on another file system than the home folder's can't follow: the move
fails with `EXDEV`, Files says so and nothing is copied. See the decision record
[0047](../../../../docs/adr/0047-files-reaches-the-whole-filesystem-the-trash-stays-one-folder.md).

## The Trash is a folder

Moving an entry to the Trash moves it into `library/trash/items/` in your home
folder, and writes a small record beside it saying where it came from, so Put Back
knows. Nothing is deleted until you empty the Trash, so a mistake costs a move, not
the file. Files keeps one undo step, for all its windows, because a longer history
would have to say what to do when a folder it names has changed; the Trash is the
longer memory. See the decision records
[0047](../../../../docs/adr/0047-files-reaches-the-whole-filesystem-the-trash-stays-one-folder.md) and
[0017](../../../../docs/adr/0017-the-trash-is-a-folder-of-the-users-library-with-a-record-file-per-entry.md).

## Why a rename is a field in the row

A rename puts a text field where the name is, so the name is edited where you see it.
The list builds only the rows on screen, so Files scrolls to the row, waits for it to
be built and swaps its widget for a field; anything that moves you elsewhere, such as
a click or a menu pick, closes the field and renames nothing.

## What Files remembers

Files keeps your open windows, each with its folder, sort and hidden choice, in its
`windows` config. The config is sent to the config service by the config library as
soon as the loop is idle again, and once more as Files quits, for at most a second.

Your pinned folders aren't Files' own: they come from the
[pinned-places service](../../../services/org.solibre.pinned-places/docs/README.md)
through its client library, which Files and Text Editor both use. A folder you add
to the sidebar, in any window, shows at once in every other window, and so does a
change made by another app, such as a pin from Text Editor's windows or a hand edit
of the stored list. Rename a pinned folder or move it to the Trash and the service
moves or drops the pin. Files waits up to a second for the service at its start and
again as it quits, and with no service it keeps the pins in memory.

## Why the list builds only the rows it shows

A folder can hold 10,000 entries, and a list asks its builder for a row only when it
is on screen. Files keeps a record of each row it has built and forgets it when the
list drops the row, so selecting a row restyles the old and new rows in place and
rebuilds nothing. Files reads at most 10,000 entries, in the order the file system
gives them, and says so when there are more.

## Why names are sorted the dock's way

Folders first, then everything else, each by name with ASCII letters lowered and
compared by code point, then by the name itself. It is the order the dock uses for
apps, and it needs no locale, which the OS does not have yet.

## Why the folder list is a library of its own

Files' sidebar and list of a folder live in the
[file-chooser library](../../../libraries/org.solibre.file-chooser/docs/README.md), apart
from the window around them: a `Browser` (the folder, the history and the selection),
a `Listing` (the rows), the place names and `FolderView`, which draws the sidebar and
the list over a `Browser` and tells its owner when a document is activated. Reading a
folder, an entry's texts and the operations are the
[file-operations library](../../../libraries/org.solibre.file-operations/docs/README.md).
Text Editor's and Spreadsheet's Save and Open windows show the same folder list, so
all three link the libraries instead of copying them, and each names only their entry
headers. Files' window is the toolbar, the status bar and the fields around a
`FolderView`.

## What the toolkit gives it

Files keeps no modifier tracking of its own: a key and a click carry the modifier
keys held at the time (`Key::modifiers`, `Click`), which the list's selection rules
and the shortcuts read. The list's Home, End, Page Up and Page Down keys are the
toolkit list's, paged by its visible height; type-ahead is opted into with
`List::SetTypeAhead`. The toolbar, the path as a breadcrumb bar, the search field
and the status bar are the toolkit's, and Empty Trash is a prompt dialog whose
`DialogHandle` Files keeps, so a click that arrives as the dialog goes raises
nothing dead.
