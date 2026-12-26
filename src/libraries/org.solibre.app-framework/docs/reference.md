# Reference

Everything is in namespace `solibre::appframework`. The complete API pages come
from `make docs`.

## `<solibre/app-framework/document.h>`

| Name | What it is |
| --- | --- |
| `Document` | An open document: `Show`, `Settle`, `Undo`, `Redo`, and `Refused` for a rejected edit. It owns an undo stack. |
| `Document::Read(bytes)` | Takes a file's bytes as the content: staged for `Show`, or, on an open document (a reload), replacing what the window shows. A failed `Read` leaves the content as it was and pushes no step (R33). |
| `Document::Refused()`, `Document::Accepted()` | What an app tells the controller after `Read` returned: `Refused()` when its window could not hold the content (No memory), `Accepted()` when the window holds what `Read` last gave. Before the first `Accepted()` the window closes as an open's does; between a reload's `Read` and the next `Accepted()` the refusal is the reload's and the step and clean mark go back; after, the window stays and the document is edited (R15, R33, ADR 0038). |
| `Document` undo defaults | Every document's stack keeps at most 100 steps and 250 MiB of the memory held through its port, a `Reload` step's snapshot and copy included; a document's constructor may set other limits, which the controller leaves (R47). |
| `DocumentOptions` | The app's wording and menus: `alert_title`, `unreadable`, `too_big`, `untitled_name`, `extension`, `edit_menu`. |
| `DocumentController` | The open documents of an app over its application: `Start()`, then the `File` menu, saving, closing and quitting. A document is destroyed in the turn its window closes, before the window is, however it closes; one whose `Show` is refused is dropped in the same turn, and one the app closes is gone before `Close` returns. |
| `DocumentController(…, watcher, recent)` | The same over a `FileWatcher` and a `RecentStore` the caller owns, for tests; the first form opens the system's watcher (every document untracked when it cannot) and `MakeRecentStore` (R8, R26). |
| Tracking | A document with a file is followed from its open or save: Moved changes its path and title (R9), a rename above the file is found by asking the watcher before each Save (R10), Deleted or a move to the Trash leaves it open and edited, its Save acting as Save As (R11, R13), and its own saves report nothing (R12). Changed shows the Changed alert (R14, R35); Keep As-Is makes it edited (R16), Reload is one undo step (R15, R34). |
| `ShowDocumentWindow` | Makes the window of a document; the window is closed when `build` fails. |

## `<solibre/app-framework/document_files.h>`

| Name | What it is |
| --- | --- |
| `FileId`, `ReadFailure`, `Refusal` | The file's identity and the reasons a read is refused. |
| `FileBytes`, `FreeBytes`, `Chunks`, `ChunkSink` | The bytes read, and how a save streams them. |
| `DocumentFiles` | The port to read, save and test a file; `SystemDocumentFiles` implements it. |
| `IsText` | Whether bytes are text the apps may open. |

## `<solibre/app-framework/recent_store.h>`

| Name | What it is |
| --- | --- |
| `RecentStore` | The list of recent documents held between runs: `Load()` and `Store(paths)`, newest first. |
| `MakeRecentStore(application)` | The store of the app's state folder, `recent.kdl` under `/users/user/library/state/editions/<edition>/<app id>/` (R26, R27); in memory when the app has no id, an id with `/` or a leading `.`, or the system names no valid edition. |

The File menu gains Open Recent after Open…: the entries newest first with a
`Clear Menu` (R19 to R25). A path is put first when a document opens from or
is saved to a file (R20), follows a Moved document (R21), and drops when
nothing is at it (R23, R24).

## `<solibre/app-framework/file_chooser.h>`

`SaveTarget`, `ChooserAnswers`, `FileChooser` and `FileChoosers`: the Save and
Open windows as the controller sees them.

## `<solibre/app-framework/save_and_open.h>`

| Name | What it is |
| --- | --- |
| `Pins` | An optional reference to the file-chooser library's pin store. |
| `MakeFileChoosers(application, pins)` | The Save and Open windows over the system's folders. |
| `MakeFileChoosers(application, folders, home, pins)` | The same over the `FolderSource` and home given: the form tests use. |

## Link

The shared library `libsolibre-app-framework.so.0` exports its names by version
node `SOLIBRE_APP_FRAMEWORK_0`. A program that links it lists it, the toolkit,
the undo library and the C++ runtime in `NEEDED`.
