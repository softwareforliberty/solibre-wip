# The memory library

For app and component authors. `org.solibre.memory` holds where an app's data
gets its memory: a port that says when it can't give any, and three small
containers over it, `FallibleVector`, `FallibleText` and `FallibleArray`, that
report the same. The undo library's stack, the toolkit's rope, Spreadsheet's
cells and Text Editor's documents allocate through it.

```cpp
#include <solibre/memory/memory.h>   // namespace solibre::memory
```

The library is one header, C++23. It uses no exceptions and no RTTI, starts no
thread and names the standard library alone. It is public: any app may include
it. It has no shared library, only a manifest, so an app that includes it links
nothing for it.

## The pages

The docs are in four kinds. Pick the one that matches what you need now.

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | learn the library by keeping a list of names that can run out of memory |
| [How-to guides](how-to.md) | do one task: allocate through your own port, test a failed allocation, size a vector once |
| [Reference](reference.md) | look up a type, a call or what a refusal does to a container |
| [Explanation](explanation.md) | understand why no `std::` container holds this data, and why the library is separate from the toolkit |

`make docs` builds the complete API pages from the header into
`build/docs/org.solibre.memory/html/`.

## Also

- [The spec](../../../../docs/specs/app-framework/spec.md) says exactly what the
  library does (R31), and
  [the design](../../../../docs/specs/app-framework/design.md) how it is built.
- [ADR 0036](../../../../docs/adr/0036-the-memory-port-is-a-header-only-public-library.md)
  records why the port and containers are a library of their own, and
  [ADR 0026](../../../../docs/adr/0026-the-memory-port-and-owned-descriptor-are-toolkit-headers.md)
  why data allocates through a port.
- [The toolkit's docs](../../org.solibre.toolkit/docs/README.md) say what the
  toolkit does with the port.
- [The docs index](../../../../docs/README.md) links the docs of every component.
