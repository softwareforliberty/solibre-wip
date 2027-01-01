# Reference

Everything is in `namespace solibre::filechooser`. The complete API pages are
built by `make docs` from the entry-point headers below.

## Entry-point headers

| Header | Holds | Needs the toolkit |
| --- | --- | --- |
| `pins_port.h` | `PinStore`, `PinRefusal` | no |
| `listing.h` | `Row`, `Listing`, `Column`, `ViewOptions`, `Arrangement`, `Arrange` | no |
| `reach.h` | `Extent` (`kHome`, `kWhole`), `Reach`, `Reaches` | no |
| `sidebar.h` | `kComputerName`, `PlaceName`, `SidebarButton`, `SidebarButtons`: the places, pins and Trash the sidebar list shows, one row each (the type keeps its name; a `SidebarButton` is a row's place) | no |
| `browser.h` | `Browser`, `RowSelection`, `Activation`, `Crumb`, `Writable`, `Enclosing`, `ShowEnclosing` (it includes `reach.h`) | no |
| `go_to.h` | `GoToReason`, `GoToRefusal`, `ShownText`, `GoTo` | no |
| `navigation_keys.h` | `NavigationKey`, `NavigationKeyOf`, which takes the toolkit's `Modifiers` | `modifiers.h` only |
| `list_selection.h` | `ListSelection` | yes |
| `path_bar.h` | `PathBar` | yes |
| `folder_view.h` | `FolderView` | yes |
| `navigation.h` | `Navigation`, `Closing` | yes |
| `folder_chooser.h` | `FolderChooser`, the Save and Open windows | yes |

A header that does not need the toolkit names only standard headers and the
file-operations library's. `navigation_keys.h` also names the toolkit's
`<solibre/toolkit/modifiers.h>`, a header-only value type, and no other toolkit
header.

## Keys

| Key | Does |
| --- | --- |
| Super+Shift+G | opens Go to Folder's field |
| Super+Left, Super+Right | Back, Forward (Files' windows; the Save and Open windows leave them alone) |
| Super+Up | Enclosing Folder (Files' windows; the Save and Open windows leave it alone) |
| Up, Down | move the selected row |
| Return | opens the selected row (Open window) |
| Escape | closes Go to Folder's field, or answers none |

## Go to Folder's refusals

| Reason | When |
| --- | --- |
| `kNotPath` | the text is empty, relative, or has an empty, `.` or `..` segment |
| `kOutsideHome` | a home extent only: the path is, or resolves, outside the home folder |
| `kNoFolder` | the path does not resolve to a folder |
| `kTrash` | the window's `Reach` does not reach the Trash and the folder is at or below it |

The Save and Open windows, whose reach is `{kHome, false}`, show one line for
`kNotPath` and `kOutsideHome`: `Only folders in your home folder can be shown`.
Files' own texts tell them apart.

`~` is the home folder, `~/p` a path below it, and with a whole extent an absolute
path or `/` also goes.

## Closing reasons of Go to Folder's field

`kEnter`, `kEscape`, `kFolderChanged` and `kFocusLost`.

## Dependencies

The toolkit, the file-operations library and the C++ runtime. No header of the
config library or of the pinned-places client.
