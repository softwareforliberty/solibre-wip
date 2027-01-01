# Reference

## The window

Titled with the shown folder's name: `Computer` for `/`, `Home` for the home
folder, `Desktop`, `Documents`, `Downloads`, `Music`, `Pictures` and `Videos` for
its six, `Trash` for the Trash, else the folder's own name. Outside the home
folder and the Trash the path bar's buttons start at `Computer`, as in
`Computer › system › current`. A name over 128 bytes is cut and ends in `…`; a
byte that is not valid UTF-8 shows as U+FFFD. 800 by 480 units, at least 600 by 320,
resizable.

| Part | Content |
| --- | --- |
| Sidebar | 168 units wide: `Computer`, the places, the pinned folders (anywhere), then `Trash`; the shown one is filled |
| Toolbar | 40 units high: `‹` (Back), `›` (Forward), the path bar and the filter field (placeholder `Filter`) |
| Header row | `Name`, `Kind`, `Size`, `Modified`, each a sort button |
| List | rows 28 units high: icon, name, kind, size and modified |
| Status bar | a full-width, small bar 22 units high with its edge line, holding one growing, centered label: `<n> items, <size>` and, with a selection, ` — <name>, <size>`; or, in its place, the message of a refused rename or failed operation |

## The list

- Names starting with `.` are left out until `Show Hidden Files`. Folders come first,
  then the rest, each part by the sorted column.
- Kind and size are `Folder` and `<n> items` for a folder, the kind of the extension
  and the size for a regular file, `Link` for a symbolic link, and `Other` for the rest.
- A size reads `<n> bytes` (`1 byte`) below 1,000, else one decimal of KB, MB, GB or
  TB, powers of 1,000.
- A folder's first 10,000 entries are read; past them the list ends with `More items
  not shown`.

## Keys and clicks

| Input | Does |
| --- | --- |
| a click on a row | selects it |
| a click of count 2, or Super+O | opens the selected folder, or asks for the document to open, in Spreadsheet when its name ends in `.csv` and in Text Editor otherwise; any other entry does nothing |
| F2, Enter, or a slow second click | rename the selected entry; nothing in a read-only folder |
| Up, Down, Home, End, Page Up, Page Down | move the selection |
| letters | select the first row starting with them |
| Super+Backspace | Move to Trash; nothing in a read-only folder |
| Super+Shift+N, Super+D | New Folder, Duplicate; nothing in a read-only folder |
| Super+Z | Undo |
| Super+Left, Super+Right | Back, Forward |
| Super+Up | Enclosing Folder; nothing at `/` or in the Trash |
| Escape | closes a rename or Go to Folder field, or clears the filter |

## The menus

| Menu | Items |
| --- | --- |
| `File` | `New Window` (Super+N), `New Folder` (Super+Shift+N), `Open` (Super+O), `Close Window`; `Properties` (Super+I), `Rename`, `Duplicate` (Super+D); `Move to Trash`, `Put Back`, `Empty Trash…`; `Add to Sidebar`, `Remove from Sidebar` |
| `Edit` | `Undo …` (Super+Z) |
| `View` | `Show Hidden Files` (checked while hidden entries show), `Filter` (Super+F) |
| `Go` | `Back`, `Forward`, `Enclosing Folder`, `Go to Folder…` (Super+Shift+G) |

An item that can't act is disabled. Files has no Settings, so `Settings…` in its app
menu is disabled.

## Limits

| What | Limit |
| --- | --- |
| Windows | none of its own; the display allows 256 for an app connection and 64 MiB of window pixels |
| Entries read from a folder | 10,000 |
| Name shown | 128 bytes |
| Pinned folders | 16, each path up to 1,024 bytes |
| Remembered windows | 8 |
| Duplicate | 64 MB or 1,000 entries |

## Where it lives

The app id is `org.solibre.files`, its bundle `applications/files.app/` in the
image. The Trash is the folder `library/trash/` of your home folder, holding the
entries under `items/` and a record of where each came from, which may be any
absolute path outside the Trash. Entries reach it by moves only, so one on another
file system can't. The windows are
kept in the `windows` config of `org.solibre.files`; the pinned folders come from the
[pinned-places service](../../../services/org.solibre.pinned-places/docs/reference.md)
and follow every change live.
