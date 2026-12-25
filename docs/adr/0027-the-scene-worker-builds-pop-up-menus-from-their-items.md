# 27. The scene worker builds pop-up menus from their items

Status: amended by 0039

A pop-up menu's hover and closing must work while its app hangs
(toolkit-parts R25), and the desktop's menus must keep their look. So an
app sends a menu's items, not widgets, and the scene worker builds its
scene by the desktop's Menus look, closes it on a pick or Escape, and
answers once with the picked item, kept for a busy app. The core, which
trusts no worker, closes an app's pop-up itself on a press outside it,
focus moving or its owner going, and tells the worker, which answers
none, so a worker can't keep a pop-up over the screen. The desktop's menus are built by the same code from the items
its `menu` windows carry, the desktop keeping its own rules for when they
close.

## Considered options

- **Toolkit widgets in a window, as the desktop drew its menus:** a click
  on an item waits for the app to close the menu.
- **Widgets for the desktop and the worker's builder for apps:** two
  renderings of one look to keep equal.

## Consequences

- The worker holds the menu look; a later look change is made there. The
  look's sizes, and the largest pop-up they give, live in the shared
  scene `menus.h`, so the core's size check follows the look.
- Keyboard navigation of menus, when it comes, is the worker's.
