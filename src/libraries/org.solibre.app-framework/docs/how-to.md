# How-to guides

## Choose the app's wording

Fill a `DocumentOptions` and pass it to the controller: `alert_title`,
`unreadable`, `too_big`, `untitled_name`, `extension` (added to a saved name
with no `.`) and `edit_menu` (adds Undo and Redo).

## Show the pinned folders in the Save and Open windows

Give `MakeFileChoosers` a `Pins`:

```cpp
auto choosers = MakeFileChoosers(
    application, Pins(std::reference_wrapper<filechooser::PinStore>(pins)));
```

With no `Pins` the windows show no pinned folders. The pin store itself is the
file-chooser library's port (`<solibre/file-chooser/pins_port.h>`), which an app
may name in `main.cc` alone.

## Test an app without the system's files or folders

Use the second form of `MakeFileChoosers`, which takes a `FolderSource` and a
home folder, over the file-chooser library's fakes (`FakeFolders`), and give the
controller a fake `DocumentFiles`. The app framework's own tests do so in
`tests/support/`.

## Open a file from the command line

The controller opens a document on each path the app was started with, and on
each `open` message later. Nothing else is needed in `main.cc`.

## Let a document be reloaded

The controller follows each document's file and, on a change, asks the user
whether to reload. Reload calls `Read` again on the open document, so make
`Read` replace what the window shows when the window exists, swap in the new
content only on success, and push no undo step: the framework registers the
one `Reload` step. After `Read` returned, tell the controller what the window
did: `Accepted()` when it holds the content, `Refused()` when it could not
hold it. An app that never calls `Accepted()` keeps `Refused()`'s first
meaning.

## Keep a recent list

Nothing is needed: the controller reads and writes the app's `recent.kdl`
through `MakeRecentStore` and adds Open Recent to the File menu. Pass a
`RecentStore` of your own to the second controller form to keep the list
elsewhere, or a fake in a test.

## Add a document type

Make a `Document` subclass, return it from your `MakeDocument`, and write and
read its bytes through the `DocumentFiles` the controller gives: a refusal of
the read is shown as the app's `unreadable` alert.
