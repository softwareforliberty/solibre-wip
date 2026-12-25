# Tutorial: give an app its Save and Open windows

You will give a small app the Save and Open windows, with the pinned folders in
their sidebar. It takes about ten minutes. You need the source tree and a build.

## 1. Link the library

An app's `LINKS` lists `org.solibre.toolkit`, `org.solibre.file-operations` and
`org.solibre.file-chooser`. The app's program names only entry-point headers, and
the Makefile never names a source of the library.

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

Give the document layer the chooser; it asks for a window when the user saves or
opens a document, and tells you the chosen file through the library's own
`ChooserAnswers`. An app that edits documents rarely does this itself: it links the
[app framework](../../org.solibre.app-framework/docs/README.md), whose
`MakeFileChoosers` builds these windows for it. The windows are laid out with the toolkit's card layout, so
they match its dialogs; you set no padding or buttons.

## 4. Show the pinned folders

Pass a `PinStore` as the fourth argument. Text Editor passes the pinned-places
client's adapter; Spreadsheet passes none and so shows none.

```cpp
filechooser::FolderChooser chooser(application, folders, home, &pins);
```

## 5. Try Go to Folder

Open a Save or Open window and press Super+Shift+G. A field shows the folder;
type `~/documents` and press Enter. A text that names no folder, or one outside
the home folder, leaves the field open and shows a line saying why.

## Next

- [The how-to guides](how-to.md) show how to build your own window.
- [The explanation](explanation.md) says why the app never reads the folder.
