# The toolkit

For app authors. You build a window out of retained widget objects, set their
properties, and give them callbacks. The scene worker lays the window out,
draws it, animates it and keeps it responsive, so your app only says what the
window holds and reacts to what the user does.

```cpp
#include <solibre/toolkit/toolkit.h>   // namespace solibre::toolkit
```

The toolkit is C++23, uses no exceptions and no RTTI, and every call that can
break a rule gives a `std::expected<T, Error>`. Everything but
`Application::Post` is used from the thread that calls `Application::Run`.

## The pages

The docs are in four kinds. Pick the one that matches what you need now.

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | build a window with a label, a field and a button, from nothing |
| [How-to guides](how-to.md) | do one task: a long list, an animation, amending an edit, keeping work off the event loop, editing a text of any size, opening a document, showing a dialog, undo and redo, choosing the kind of a window, running an app, making a document app, giving a widget a tooltip, building a window with a stack sidebar or a sidebar list |
| [Reference](reference.md) | look up a class, a call, an error or a limit |
| [Explanation](explanation.md) | understand commits, sessions, not responding, text areas, why the toolkit holds dialogs and documents, why widgets are retained objects, and how the sidebar is made of parts |

`make docs` builds the complete API pages from the public headers into
`build/docs/org.solibre.toolkit/html/`.

## Also

- [The spec](../../../../docs/specs/toolkit-demo/spec.md) says exactly what the
  toolkit does, and [the design](../../../../docs/specs/toolkit-demo/design.md)
  how it is built; [toolkit-parts](../../../../docs/specs/toolkit-parts/spec.md)
  adds the parts every app shares (tabs, toolbars, pop-up menus, undo, the
  window kinds, modifier keys and the run);
  [toolkit-showcase](../../../../docs/specs/toolkit-showcase/spec.md) adds
  the sidebar list, split view, page stack, stack sidebar, checkbox, radio
  group, select and tooltips.
- [The demo's docs](../../../applications/org.solibre.demo/docs/README.md) show the toolkit at
  work, and [the display's](../../../services/org.solibre.display/docs/README.md) say what
  is on the other side of the connection.
- [The docs index](../../../../docs/README.md) links the docs of every component.
