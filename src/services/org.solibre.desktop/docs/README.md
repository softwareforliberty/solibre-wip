# The desktop

For users and app authors. The desktop is the program that draws the menu bar
along the top of the screen and the dock along the bottom. The bar shows the
menus of the focused app, and the dock shows a tile for every app on the
system: a blue background for a running app and a green one for the focused
app. It is an ordinary client of the display with a few extra rights, and it is
built only on the toolkit's public API.

The display's startup file starts it (`desktop`), and the display starts it
again if it ends.

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | start the OS and use the bar, the menus and the dock, step by step |
| [How-to guides](how-to.md) | quit or force quit an app, open an app's About, give an app a menu, a shortcut or a Settings item |
| [Reference](reference.md) | look up the bar, the menus, the dock, the shortcuts and the limits |
| [Explanation](explanation.md) | understand why the menus are drawn by the desktop and not by the app, and what the desktop may and may not do |

## Also

- [The spec](../../../../docs/specs/desktop/spec.md) says exactly what the desktop
  does, and [the design](../../../../docs/specs/desktop/design.md) how it is
  built.
- [Files' docs](../../../applications/org.solibre.files/docs/README.md) are for the first app
  that runs on it, [the toolkit's](../../../libraries/org.solibre.toolkit/docs/README.md)
  for writing one, and [the display's](../../org.solibre.display/docs/README.md)
  for the service it talks to.
- [The docs index](../../../../docs/README.md) links the docs of every component.
