# The undo library

For app and component authors. `org.solibre.undo` holds an undo stack with no
user interface and no event loop: a list of steps, each a reversal that undoes
a change and registers the change back as its redo. The library is public
(app-framework R1): any app may link it, and its entry-point headers are a
stable ABI, under the version node `SOLIBRE_UNDO_0`. The toolkit links it to
give windows and documents their stacks.

```cpp
#include <solibre/undo/undo_stack.h>   // namespace solibre::undo
```

The library is C++23, uses no exceptions and no RTTI, starts no thread and
names no toolkit header. Its shared library needs only the C++ runtime.

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | learn the stack by making a number you can undo and redo |
| [How-to guides](how-to.md) | do one task: group steps, limit the stack, mark a save, test with a fake memory |
| [Reference](reference.md) | look up a header, a call or a refusal |
| [Explanation](explanation.md) | understand turns, why a reversal registers its own opposite, and the stand-ins |

`make docs` builds the complete API pages from the entry-point headers into
`build/docs/org.solibre.undo/html/`.

## Also

- [The spec](../../../../docs/specs/app-framework/spec.md) says exactly what the
  library does, and [the design](../../../../docs/specs/app-framework/design.md)
  how it is built.
- [The docs index](../../../../docs/README.md) links the docs of every component.
