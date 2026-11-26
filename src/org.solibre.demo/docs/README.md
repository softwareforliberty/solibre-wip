# The demo

For anyone running it. The demo is a window that shows what the toolkit and
its scene worker do: layout, text in several scripts, buttons, fields,
scrolling, a long list, an animation, resizing, and what happens when the app
stops answering. It is also the app the second smoke boot starts.

`make run` boots the OS in QEMU; the display's startup file starts the demo, so
its window shows over the card. The demo takes no option and runs under the
identity it was started with.

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | run the demo and try each part, in order |
| [How-to guides](how-to.md) | try the freeze, resize the window, kill the demo, run it by hand |
| [Reference](reference.md) | look up what each part is, its limits and its keys |
| [Explanation](explanation.md) | understand what the demo shows and why it is built as it is |

## Also

- [The spec](../../../docs/specs/toolkit-demo/spec.md) says what the demo does,
  and [the design](../../../docs/specs/toolkit-demo/design.md) how it is built.
- [The toolkit's docs](../../org.solibre.toolkit/docs/README.md) are for
  writing an app like it, and [the display's](../../org.solibre.display/docs/README.md)
  for what draws it.
- [The docs index](../../../docs/README.md) links the docs of every component.
