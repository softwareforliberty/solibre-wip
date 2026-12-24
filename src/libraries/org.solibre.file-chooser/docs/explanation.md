# Explanation

## Why a library, not part of the toolkit

ADR 0021 puts every UI part more than one app could use in the toolkit, and other
platforms ship a file chooser as stock. Solibre's Save and Open windows are headed
elsewhere: the file portal will show them from a trusted service, so that a
sandboxed app sees only the file the user chose, never the folders. The folder
list, path bar, sidebar, Go to Folder and the windows are therefore a library of
their own, which Files, the apps that save documents and, later, the portal's
service link. An app reaches the windows only through the library's own
`FileChooser` and `ChooserAnswers` (or the app framework's port over them),
which the portal can answer in their place without the app changing.
[ADR 0030](../../../../docs/adr/0030-the-file-chooser-is-a-library-not-part-of-the-toolkit.md)
records this as the "reason the toolkit can't hold the code" that ADR 0021 asks
for. No call of the windows' entry-point header reads or sets their folder, rows
or selection, since the portal could not answer one.

## The pins port

The library never talks to the pinned-places service or reads a config. The app
hands it a `PinStore`, and the app's edge implements it: Files and Text Editor
use the pinned-places client's adapter. The windows read the list when they open
and follow the store's `OnChanged` while open. Spreadsheet hands none, and its
sidebar shows no pinned folder. One pinned folder source means a pin made in
Files appears in every open window at once (no app reads another's config,
ADR 0029).

## The sidebar is the toolkit's sidebar list

The sidebar of places is a `SidebarList<std::size_t>`, 168 units wide, each row
valued by its place's index. The list is the toolkit's, so Up, Down, Home and
End move among the places and show their folders, as a click does, with no key
code here. It keeps the row of the same index when its rows are rebuilt, and a
pin added or removed above the shown folder moves that folder's index, so
`RebuildSidebar` always selects the shown folder's row afterwards.

## Pure cores and views

The browser, listing, sidebar, Go to Folder and the navigation keys are pure: no
widget, no system call. The views (`FolderView`, `PathBar`, `Navigation`, the
windows) are over the toolkit. A pure header names only standard headers and the
file-operations library's; a view header may also name the toolkit's and the other
view headers. The one toolkit header a pure part names is `modifiers.h`: the
navigation keys take the toolkit's `Modifiers` as the window's key carries them,
so no copy of the modifiers sits in the library. The gate holds all these rules.

## The windows use the toolkit's card layout

The Save and Open windows make their content with the toolkit's `SetCardContent`
and the row of their Cancel and Save or Open buttons with `AddButtonRow`, as the
toolkit's dialogs and the About window do. The library keeps no padding, gap or
button row of its own, so a change to the toolkit's card changes every window.

## Icons

The library names no icons folder, bundle folder or icon file. It maps each entry
kind and place to a toolkit `StockIcon`, which the toolkit finds in the icon theme
(`org.solibre.icons` by default). An app no longer passes Files' bundle folder.

## What isn't done yet

The file portal's service that shows these windows; choosing an icon theme; and
Files showing `/` and the system folders are later tasks.
