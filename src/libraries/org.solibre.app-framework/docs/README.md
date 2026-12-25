# The app framework

For authors of apps that edit documents. `org.solibre.app-framework` holds
what such an app shares: the document layer (a `Document`, the
`DocumentController` that keeps a window per document, the save and open
rules, the alert texts and the `DocumentFiles` port) and the Save and Open
windows (`FileChoosers`, built by `MakeFileChoosers` over the file-chooser
library). The library is public (app-framework R8, R10): any app may link it,
and its entry-point headers are a stable ABI, under the version node
`SOLIBRE_APP_FRAMEWORK_0`. Text Editor and Spreadsheet link it instead of the
two file libraries.

```cpp
#include <solibre/app-framework/document.h>        // solibre::appframework
#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/app-framework/save_and_open.h>
```

The library is C++23, uses no exceptions and no RTTI. It links the toolkit,
the undo library, the C++ runtime and the two file libraries, so an app that
links it needs none of them by name.

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | make a small document app: a document, a controller, and a Save and Open |
| [How-to guides](how-to.md) | do one task: open on a file, save, ask before closing, test with fakes |
| [Reference](reference.md) | look up a header, a type or a call |
| [Explanation](explanation.md) | understand why documents left the toolkit, the settle step and the bridge |

`make docs` builds the complete API pages from the entry-point headers into
`build/docs/org.solibre.app-framework/html/`.

## Also

- [The spec](../../../../docs/specs/app-framework/spec.md) says exactly what the
  library does, and [the design](../../../../docs/specs/app-framework/design.md)
  how it is built.
- [The docs index](../../../../docs/README.md) links the docs of every component.
