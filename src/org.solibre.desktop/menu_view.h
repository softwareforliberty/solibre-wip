// A menu's window (desktop R24 to R27, Menus): a column of items below its
// title, each a button with its title at the left and its shortcut at the
// right, and a line for a separator.
#ifndef SOLIBRE_DESKTOP_MENU_VIEW_H_
#define SOLIBRE_DESKTOP_MENU_VIEW_H_

#include <cstddef>
#include <functional>

#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "core/menu_content.h"

namespace solibre::desktop {

class MenuView {
 public:
  /// What the menu's presses do: a press on the item of a row, and the Escape
  /// key while the menu has keyboard focus.
  struct Presses {
    std::function<void(std::size_t)> item;
    std::function<void()> escape;
  };

  /// A menu window made by `desktop`, which outlives it.
  MenuView(toolkit::Desktop &desktop, Presses presses);

  /// Opens the window of `menu` below `anchor`, a title of the bar, closing
  /// the open one first; false when the window can't be made.
  [[nodiscard]] bool Open(const toolkit::Widget &anchor, const Menu &menu);
  /// Closes the open window, if there is one.
  void Close();
  [[nodiscard]] bool IsOpen() const { return window_ != nullptr; }

 private:
  toolkit::Desktop *desktop_;
  Presses presses_;
  toolkit::Window *window_ = nullptr;
};

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_MENU_VIEW_H_
