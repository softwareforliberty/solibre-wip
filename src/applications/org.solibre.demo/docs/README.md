# The demo

For anyone running it. The demo is a window that shows what the toolkit and
its scene worker do: layout, text in several scripts, buttons, fields,
scrolling, a long list, an animation, resizing, and what happens when the app
stops answering. It is also the app the second smoke boot opens from the dock.

`make run` boots the OS in QEMU, and the desktop's dock has a tile for the demo,
named Toolkit Demo. Click it and the window opens; the startup file starts only
the desktop. The demo takes no option and runs under the identity it was started
with. Closing its window leaves it running, as every app does; its tile opens the
window again.

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | run the demo and try each part, in order |
| [How-to guides](how-to.md) | try the freeze, resize the window, kill the demo, try the dialogs and the file chooser |
| [Reference](reference.md) | look up what each part is, its limits and its keys |
| [Explanation](explanation.md) | understand what the demo shows and why it is built as it is |

## Also

- [The spec](../../../../docs/specs/toolkit-demo/spec.md) says what the demo does,
  and [the design](../../../../docs/specs/toolkit-demo/design.md) how it is built;
  [toolkit-showcase](../../../../docs/specs/toolkit-showcase/spec.md) made it a
  sidebar of eight pages that show every widget.
- [The toolkit's docs](../../../libraries/org.solibre.toolkit/docs/README.md) are for
  writing an app like it, and [the display's](../../../services/org.solibre.display/docs/README.md)
  for what draws it.
- [The docs index](../../../../docs/README.md) links the docs of every component.
