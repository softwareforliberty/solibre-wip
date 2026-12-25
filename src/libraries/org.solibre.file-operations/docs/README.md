# The file-operations library

For app and component authors. `org.solibre.file-operations` holds what an app
needs to work on files without a toolkit: reading a folder, the texts that
describe an entry, numbered names, path rules, and the operations New Folder,
Rename, Move to Trash, Put Back, Empty Trash and Duplicate with the Trash and its
records. The library is public (app-framework R19): any app may link it, and
its entry-point headers are a stable ABI, under the version node
`SOLIBRE_FILE_OPERATIONS_0`. Files, the demo, the file-chooser library and the
app framework link it, and any app may (R29).

```cpp
#include <solibre/file-operations/operations.h>   // namespace solibre::fileoperations
```

The library is C++23, uses no exceptions and no RTTI, starts no thread and names
no toolkit, config or pinned-places header. Its shared library needs only the
C++ runtime. Its entry-point headers are the only files of the bundle another
bundle includes; `system.h`, the one that reaches the system, is for a program's
`main.cc` and for tests.

## The pages

The docs are in four kinds. Pick the one that matches what you need now.

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | learn the library by reading a folder, making a folder and moving it to the Trash |
| [How-to guides](how-to.md) | do one task: keep an undo history, test against the fakes, show an entry's texts, check a name |
| [Reference](reference.md) | look up a header, a call, a limit or a refusal |
| [Explanation](explanation.md) | understand why it is a library with no toolkit, why the Trash is not a service, and how the ports and the edge split |

`make docs` builds the complete API pages from the entry-point headers into
`build/docs/org.solibre.file-operations/html/`.

## Also

- [The spec](../../../../docs/specs/file-libraries/spec.md) says exactly what the
  library does, and [the design](../../../../docs/specs/file-libraries/design.md)
  how it is built.
- [The file-chooser library](../../org.solibre.file-chooser/docs/README.md) is
  built over this one.
- [ADR 0030](../../../../docs/adr/0030-the-file-chooser-is-a-library-not-part-of-the-toolkit.md)
  records why the Trash stays here and not in a service.
- [The docs index](../../../../docs/README.md) links the docs of every component.
