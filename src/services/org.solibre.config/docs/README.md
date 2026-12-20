# The config library

For app and component authors. Your settings live in the config service. You
declare them as a plain C++ struct, open them by name, and read values that are
always valid. You never see a file path or a file format, and you never handle a
config error.

```cpp
#include "config.h"         // namespace solibre::config
#include "config_watch.h"   // the loop watch helper, for an app's event loop
```

The library is C++23, uses no exceptions and no RTTI, starts no thread and
installs no signal handler. A `Config` is used from one thread.

## The pages

The docs are in four kinds. Pick the one that matches what you need now.

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | learn the library by building one small config from nothing |
| [How-to guides](how-to.md) | do one task: migrate a version, add an Apply and Cancel dialog, open a config that never fails, wait for the service, test against a socket, react to a hand edit |
| [Reference](reference.md) | look up a call, a type, a constraint, a scope or a limit |
| [Explanation](explanation.md) | understand why the service owns the files, what never fails, and what isn't done yet |

`make docs` builds the complete API pages from `config.h` and `core/types.h`
into `build/docs/org.solibre.config/html/`.

## Also

- [The spec](../../../../docs/specs/config-service/spec.md) says exactly what the
  library and the service do, and [the design](../../../../docs/specs/config-service/design.md)
  how they are built.
- [The docs index](../../../../docs/README.md) links the docs of every component.
