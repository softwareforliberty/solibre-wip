# 27. The scene worker builds pop-up menus from their items

A pop-up menu's hover and closing must work while its app hangs
(toolkit-parts R25), and the desktop's menus must keep their look. So an
app sends a menu's items, not widgets, and the scene worker builds its
scene by the desktop's Menus look, closes it on a pick, Escape, a press
outside or focus moving, and answers once with the picked item, kept for
a busy app. The desktop's menus are built by the same code from the items
its `menu` windows carry, the desktop keeping its own rules for when they
close.

## Considered options

- **Toolkit widgets in a window, as the desktop drew its menus:** a click
  on an item waits for the app to close the menu.
- **Widgets for the desktop and the worker's builder for apps:** two
  renderings of one look to keep equal.

## Consequences

- The worker holds the menu look; a later look change is made there.
- Keyboard navigation of menus, when it comes, is the worker's.
