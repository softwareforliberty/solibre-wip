# How-to guides

Each guide does one task. The [tutorial](tutorial.md) shows the first steps.

## Show the pinned folders

Implement `PinStore` (`pins_port.h`) over your pin source: `Pinned()` reads the
list, `Pin`, `Unpin`, `Follow` and `Drop` ask for a change and give whether the
list changed or a `PinRefusal`, and `OnChanged` adds a listener of changes that
did not come from your own requests. For the pinned-places service the client
library's `file_chooser/pinned_places_store.h` is this adapter; Files and Text
Editor include it from their `main.cc`.

## Build a folder window of your own

Make a `Browser` over a `FolderSource`, a `ListSelection`, then a `FolderView`
over them, and a `Navigation` over the browser and a `PathBar` for Go to Folder
and Back and Forward. `Features::modified_column` adds Files' Modified column.
`FolderView::OnActivated` tells you a document's path; the view never opens one.
A `Reach` of `kWithoutTrash` keeps the windows out of the Trash, as the Save and
Open windows are.

## Turn the list's keys on

`FolderView::SetListKeys(true)` turns on the toolkit list's Home, End, Page Up,
Page Down and type-ahead. The Save window leaves them off so the name field keeps
the keys; Up, Down and Return still move and answer through `OnKey`.

## Sort a restored window

`Browser::SetSort(column, descending)` sets the sort column and direction outright; restoring a remembered
window uses it rather than replaying header clicks.

## Test a window against the fakes

`tests/support/fakes.h` has `FakeFolders`, `FakePins` and `FakeRowSelection`, and
`chooser_rig.h` a rig that opens a chooser over them. An app's render test may
include them; no other file of the library's tests is shared.

## Choose which texts to show

Names, kinds, sizes and counts come from the file-operations library
(`entry_texts.h`); `Listing` and `Arrange` in `listing.h` give the rows and their
order. Do not write your own.
