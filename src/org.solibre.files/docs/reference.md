# Reference

## The window

Titled with the shown folder's name: `Home` for the home folder, `Desktop`,
`Documents`, `Downloads`, `Music`, `Pictures` and `Videos` for its six, else the
folder's own name. A name over 128 bytes is cut and ends in `…`; a byte that is not
valid UTF-8 shows as U+FFFD. 720 by 480 units, at least 480 by 320, resizable.

| Part | Content |
| --- | --- |
| Sidebar | 168 units wide, the seven places in order, each a button with the folder icon; the shown place is filled |
| Toolbar | 40 units high: `‹` (Back), `›` (Forward) and the title |
| Header row | `Name`, `Kind`, `Size` |
| List | rows 28 units high: icon, name, kind (96 wide) and size (88 wide), the last two aligned to the end |

## The list

- Names starting with `.` are left out. Folders come first, then the rest, each in
  name order as the dock orders names.
- Kind and size are `Folder` and `—` for a folder, `Document` and its size for a
  regular file, `Link` and `—` for a symbolic link, and `Other` and `—` for the rest.
- A size reads `<n> bytes` (`1 byte`) below 1,000, else one decimal of KB, MB, GB or
  TB, powers of 1,000, rounded half up: `1.5 KB`.
- A folder's first 10,000 entries are read; past them the list ends with `More items
  not shown`.
- A folder that cannot be read shows `This folder can't be opened: <reason>`, and an
  empty one `This folder is empty`.

## Keys and clicks

| Input | Does |
| --- | --- |
| a click on a row | selects it |
| a second click on it within 500 ms of the first, or Enter | opens the selected folder in that window, or asks for the selected document to be opened in Text Editor |
| Up, Down | move the selection one row; with none selected, Down takes the first row and Up the last |
| a click on a sidebar place | shows that place |
| `‹`, `›` | Back and Forward, each disabled at its end |

Files shows only the home folder and the folders below it. A document whose full path
is not valid UTF-8, a link and any other row open nothing.

## The menus

| Menu | Items |
| --- | --- |
| `File` | `New Window` (Super+N), `Close Window` (disabled while Files has no window; closes the window that last had focus) |

Files has no Settings, so `Settings…` in its app menu is disabled.

## Limits

| What | Limit |
| --- | --- |
| Windows | none of its own; the display allows 256 for an app connection and 64 MiB of window pixels |
| Entries read from a folder | 10,000 |
| Name shown | 128 bytes |

## Where it lives

The app id is `org.solibre.files`, its bundle `applications/files.app/` in the
image, and its icons `files`, `folder` and `document`.
