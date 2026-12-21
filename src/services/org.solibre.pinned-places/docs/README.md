# The pinned-places service and its client library

For app and component authors. The pinned folders, the ones a user adds to the
sidebar of Files and of the Save and Open windows, are kept by one service,
`org.solibre.pinned-places`. An app asks it for the list and tells it what
changed through a small client library, and hears of every other client's
change at once. No app reads or edits another app's config to get them.

```cpp
#include "pinned_places.h"   // namespace solibre::pinned_places
```

The library is C++23, uses no exceptions and no RTTI, starts no thread and
installs no signal handler. A `Pins` client is used from one thread. Its
header is the only file of the bundle an app includes.

## The pages

The docs are in four kinds. Pick the one that matches what you need now.

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | learn the library by opening a client, showing the list, pinning a folder and seeing another client's change |
| [How-to guides](how-to.md) | do one task: watch the client on the toolkit's loop, wait at start and exit, follow a rename, test against a socket |
| [Reference](reference.md) | look up a call, a request, a refusal, a limit or a message |
| [Explanation](explanation.md) | understand why a service owns the pins, how a change reaches every client, what happens with no service, and what isn't done yet |

`make docs` builds the complete API pages from `pinned_places.h` and
`core/pin_types.h` into `build/docs/org.solibre.pinned-places/html/`.

## Also

- [The spec](../../../../docs/specs/pinned-folders/spec.md) says exactly what the
  service and the library do, and
  [the design](../../../../docs/specs/pinned-folders/design.md) how they are built.
- [ADR 0029](../../../../docs/adr/0029-a-component-keeps-only-its-own-configs-shared-state-gets-a-service.md)
  records why a component keeps only its own configs and shared state gets a
  service.
- [The docs index](../../../../docs/README.md) links the docs of every component.
