# 40. A submenu is a window the desktop's worker opens, under an id the desktop reserves

Amends 0016, 0024 and 0027.

A menu bar submenu, such as Open Recent (file-tracking R29, R36), opens the
moment the pointer comes onto its item and sits beside its menu, outside
the menu window. So the desktop's scene worker, which already builds the
menu from its items (ADR 0027), opens and closes the submenu itself, as
one more `menu` window owned by the menu window. Window ids are the app's
to give, so the toolkit reserves a second id when the desktop makes a menu
window holding a submenu item and sends it in `create-window` as
`submenu-window`; the worker makes and destroys that window with no word
from the desktop, and always before or with its menu window. The display
core lets a desktop hold three `menu` windows, one more than before.

This amends 0024: a `menu` window may name as its owner one `menu` window
of the same app, which the core accepts besides the sender's own normal
window, and it is stacked directly above its owner in the menus layer. It
amends 0027's consequence on sizes: menus taller than the screen scroll
(file-tracking R43), so the core bounds a pop-up by the screen, not by
the look's largest pop-up, and the scrolling look (`menu_scroll`) is the
worker's.

## Considered options

- **The submenu inside the menu window:** the window would have to cover
  the screen beside the menu, taking presses meant for what is under it.
- **The desktop making the submenu window on hover:** opening waits on the
  desktop's turn, and the desktop's rules for closing would have a second
  window to follow.
- **Ids the worker picks itself:** they could clash with the desktop's own.

## Consequences

- **`MenuItemInfo`'s layout changes (an amendment to 0016).** The public
  toolkit struct `MenuItemInfo` gains `is_submenu` and `submenu`, which
  the desktop reads to make a menu window holding a submenu item. The
  struct is reached only on the desktop's path (`kNotDesktop` for any
  other connection), as toolkit-polish's `checked` was, and the desktop is
  built with the toolkit, so no app built apart holds one. The change
  breaks no app, so the ABI promise of 0016 is kept where it is made to
  apps. `Menu` keeps the layout it has on master; a test pins its size.
