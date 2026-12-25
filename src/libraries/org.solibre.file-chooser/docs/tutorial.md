# Tutorial: give an app its Save and Open windows

You will give a small app the Save and Open windows, with the pinned folders in
their sidebar. It takes about ten minutes. You need the source tree and a build.

## 1. Link the library

An app that makes the windows itself lists `org.solibre.toolkit`,
`org.solibre.file-operations` and `org.solibre.file-chooser` in its `LINKS`; an
app that edits documents lists the toolkit, the undo library and
`org.solibre.app-framework` instead (step 3). The app's program names only
entry-point headers, and the Makefile never names a source of the library.

## 2. Include the headers

```cpp
#include <solibre/file-chooser/folder_chooser.h>
#include <solibre/file-operations/system.h>   // main.cc only
```

## 3. Make the chooser

`FolderChooser` makes Save and Open windows over the folder list, as
`FileChooser`s that tell a `ChooserAnswers`. It needs a connected application, a
folder source, the home folder it never goes above and, optionally, the pinned
folders as a `std::optional<std::reference_wrapper<PinStore>>`.

```cpp
fileoperations::SysFolders folders;
filechooser::FolderChooser chooser(application, folders, fileoperations::HomeFolder());
```

Ask the chooser for a window with `chooser.Make(answers)`, where `answers` is
your own `filechooser::ChooserAnswers`; it tells you the chosen file through the
library's own types. The windows are laid out with the toolkit's card layout, so
they match its dialogs; you set no padding or buttons.

An app that edits documents rarely does this itself: it links the
[app framework](../../org.solibre.app-framework/docs/README.md), which links
this library and the file-operations library for it, and one call builds the
windows over the system's folders, the way Text Editor and Spreadsheet do:

```cpp
// An app that edits documents: no file library in its own links.
auto choosers = solibre::appframework::MakeFileChoosers(application, pins);
```

An app that does not edit documents, as Files and the demo do not, links the two
file libraries itself and makes the `FolderChooser` above, which is the direct
path. Both paths show the same windows (app-framework R10, R29).

## 4. Show the pinned folders

Pass the pinned folders as the fourth argument, an optional reference to a
`PinStore`: the pinned-places client's adapter in Text Editor, Spreadsheet and
Files. Pass nothing to show none.

```cpp
filechooser::FolderChooser chooser(application, folders, home, std::ref(pins));
```

## 5. Try Go to Folder

Open a Save or Open window and press Super+Shift+G. A field shows the folder;
type `~/documents` and press Enter. A text that names no folder, or one outside
the home folder, leaves the field open and shows a line saying why.

## Next

- [The how-to guides](how-to.md) show how to build your own window.
- [The explanation](explanation.md) says why the app never reads the folder.
