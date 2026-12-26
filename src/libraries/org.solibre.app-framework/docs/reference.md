# Reference

Everything is in namespace `solibre::appframework`. The complete API pages come
from `make docs`.

## `<solibre/app-framework/document.h>`

| Name | What it is |
| --- | --- |
| `Document` | An open document: `Show`, `Settle`, `Undo`, `Redo`, and `Refused` for a rejected edit. It owns an undo stack. |
| `DocumentOptions` | The app's wording and menus: `alert_title`, `unreadable`, `too_big`, `untitled_name`, `extension`, `edit_menu`. |
| `DocumentController` | The open documents of an app over its application: `Start()`, then the `File` menu, saving, closing and quitting. A document is destroyed in the turn its window closes, before the window is, however it closes; one whose `Show` is refused is dropped in the same turn, and one the app closes is gone before `Close` returns. |
| `ShowDocumentWindow` | Makes the window of a document; the window is closed when `build` fails. |

## `<solibre/app-framework/document_files.h>`

| Name | What it is |
| --- | --- |
| `FileId`, `ReadFailure`, `Refusal` | The file's identity and the reasons a read is refused. |
| `FileBytes`, `FreeBytes`, `Chunks`, `ChunkSink` | The bytes read, and how a save streams them. |
| `DocumentFiles` | The port to read, save and test a file; `SystemDocumentFiles` implements it. |
| `IsText` | Whether bytes are text the apps may open. |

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
