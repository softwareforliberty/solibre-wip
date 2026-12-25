# Tutorial: read a folder, make a folder, trash it

You will read your home folder, make a folder in it, move the folder to the
Trash and undo that, in a short program. It takes about ten minutes. You need the
source tree and a build of the library.

## 1. Include the headers

A program names only entry-point headers. `system.h` is for `main.cc`.

```cpp
#include <solibre/file-operations/operations.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include <solibre/file-operations/system.h>

using namespace solibre::fileoperations;
```

## 2. Make the system's ports

The library never calls the system itself: it takes ports, and `system.h` has
the system's implementation of each.

```cpp
SysFolders folders;
SysClock clock;
SysFileSystem files;
const Places places = PlacesOf(HomeFolder());
SysTrashRecords records(TrashRecordsFolder(places));
```

## 3. Read a folder

```cpp
const auto read = folders.Read(HomeFolder());
```

The result is the entries of the folder, each with its name, kind, size and
modified time, or the errno that stopped the read. A folder shows at most `kMostEntries`
(10,000) entries; the source reads one more, which is how you know there are
more.

## 4. Make an operation set

The operations take the places the home folder and the Trash are at, and a port
that keeps the step that undoes each operation. The library keeps no history,
so you give it one.

```cpp
class LastStep final : public UndoPort { /* keeps one step; see the how-to */ };
LastStep undo;
Operations operations(files, records, clock, places, undo);
```

## 5. Make a folder, trash it, undo

```cpp
const Outcome made = operations.NewFolder(HomeFolder());
const Outcome trashed = operations.MoveToTrash(HomeFolder() + "/untitled folder");
```

An `Outcome` says what was done, the folders that changed (which a window reads
again) and, when the operation was refused or failed, a `Failure` that names a
`Reason` and what its line says. No call builds a line of text: your app turns
the reason into its own message. Undo what you kept in the port.

## 6. Show the folders in Save and Open windows

If your app lets the user choose files, you have two paths (app-framework R29).
An app that edits documents links the
[app framework](../../org.solibre.app-framework/docs/README.md), which links
this library for it, and makes the windows in one call; its `LINKS` name
neither file library:

```cpp
auto choosers = solibre::appframework::MakeFileChoosers(application, pins);
```

Any other app links this library and the
[file-chooser library](../../org.solibre.file-chooser/docs/README.md) itself and
makes the windows directly, as Files and the demo do:

```cpp
filechooser::FolderChooser chooser(application, folders, HomeFolder(), std::ref(pins));
```

## Next

- [The how-to guides](how-to.md) show the port, the fakes and the name rules.
- [The reference](reference.md) lists every header.
