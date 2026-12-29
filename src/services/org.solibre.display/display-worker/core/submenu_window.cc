#include "submenu_window.h"

#include <algorithm>
#include <cmath>

namespace solibre::display {

// R36: its left at the menu's right edge, or, with no room there, its right at
// the menu's left edge; its top level with its item's, moved up to stay on
// screen.
SubmenuBox PlaceSubmenu(const SubmenuBox &menu, double item_top,
                        const SubmenuBox &size, const SubmenuBox &screen) {
  SubmenuBox placed = size;
  placed.x = menu.x + menu.width;
  if (placed.x + size.width > screen.x + screen.width) {
    placed.x = std::max(screen.x, menu.x - size.width);
  }
  const int top = menu.y + static_cast<int>(std::lround(item_top));
  placed.y =
      std::max(screen.y, std::min(top, screen.y + screen.height - size.height));
  return placed;
}

}  // namespace solibre::display
