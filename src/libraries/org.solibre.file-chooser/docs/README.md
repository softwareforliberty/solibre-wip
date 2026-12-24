# The file-chooser library

For app and component authors. `org.solibre.file-chooser` shows a folder: the
sidebar list of places and pinned folders, the list of the shown folder's rows, the
path bar, Go to Folder, Back and Forward, and the ready-made Save and Open
windows. Files uses its parts for its own window; Text Editor and Spreadsheet
reach the Save and Open windows through the app framework's `FileChoosers`,
which `FolderChooser::Make` answers with the library's own `FileChooser` and
`ChooserAnswers` (`<solibre/file-chooser/chooser.h>`).

```cpp
#include <solibre/file-chooser/folder_chooser.h>   // namespace solibre::filechooser
```

The library is public (app-framework R13): any app may link it, and its
entry-point headers are a stable ABI, under the version node
`SOLIBRE_FILE_CHOOSER_0`.

The library is C++23, uses no exceptions and no RTTI. Its shared library needs
only the toolkit, the file-operations library and the C++ runtime. It names no
config or pinned-places header: the app hands it a `PinStore`. Its entry-point
headers are the only files of the bundle another bundle includes.

## The pages

The docs are in four kinds. Pick the one that matches what you need now.

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | learn the library by giving an app its Save and Open windows |
| [How-to guides](how-to.md) | do one task: show the pinned folders, build your own folder window, test a window against the fakes |
| [Reference](reference.md) | look up a header, a class, a key or a refusal |
| [Explanation](explanation.md) | understand why it is a library and not part of the toolkit, how the pins port works, and how icons are chosen |

`make docs` builds the complete API pages from the entry-point headers into
`build/docs/org.solibre.file-chooser/html/`.

## Also

- [The spec](../../../../docs/specs/file-libraries/spec.md) says exactly what the
  library does, and [the design](../../../../docs/specs/file-libraries/design.md)
  how it is built.
- [ADR 0030](../../../../docs/adr/0030-the-file-chooser-is-a-library-not-part-of-the-toolkit.md)
  records why it is a library and not part of the toolkit.
- [The file-operations library](../../org.solibre.file-operations/docs/README.md)
  holds what it reads folders and names entries with.
- [The toolkit](../../org.solibre.toolkit/docs/README.md) is what it draws with.
- [The docs index](../../../../docs/README.md) links the docs of every component.
