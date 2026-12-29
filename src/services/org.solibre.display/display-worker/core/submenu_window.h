// Where a menu's submenu window opens (file-tracking R36, ADR 0040): beside
// its menu, level with its item. Pure: the worker, which opens and closes the
// window, gives the sizes.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SUBMENU_WINDOW_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SUBMENU_WINDOW_H_

namespace solibre::display {

/// A window's place and size, in units.
struct SubmenuBox {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
};

/// Where the submenu of `size` opens: its top level with the top of the item
/// of `menu` that is `item_top` below the menu's top, its left at the menu's
/// right edge or, with no room there on a screen of `screen`, its right at the
/// menu's left edge, moved up to stay on the screen (R36).
[[nodiscard]] SubmenuBox PlaceSubmenu(const SubmenuBox &menu, double item_top,
                                      const SubmenuBox &size,
                                      const SubmenuBox &screen);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SUBMENU_WINDOW_H_
