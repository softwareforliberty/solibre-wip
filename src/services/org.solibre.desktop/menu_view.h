// A menu's window (desktop R24 to R27, Menus): a pop-up menu of the toolkit
// over a menu window below its title in the bar, which the worker builds from
// the items (toolkit-parts R27).
#ifndef SOLIBRE_DESKTOP_MENU_VIEW_H_
#define SOLIBRE_DESKTOP_MENU_VIEW_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/pop_up_menu.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "core/menu_content.h"

namespace solibre::desktop {

class MenuView {
 public:
  /// What the menu's presses do: a press on the item of a row, and the Escape
  /// key or any other closing the worker reports while the menu is open.
  struct Presses {
    std::function<void(std::size_t)> item;
    std::function<void()> escape;
    /// A press on the item of a row's submenu: the row, then the item.
    std::function<void(std::size_t, std::size_t)> submenu_item;
  };

  /// A menu window made by `desktop`, over `application`, both of which
  /// outlive it.
  MenuView(toolkit::Application &application, toolkit::Desktop &desktop,
           Presses presses);

  /// Opens the window of `menu` below `anchor`, a title of the bar, closing
  /// the open one first; false when the window can't be made.
  [[nodiscard]] bool Open(const toolkit::Widget &anchor, const Menu &menu);
  /// Closes the open window, if there is one.
  void Close();
  [[nodiscard]] bool IsOpen() const { return window_ != nullptr; }

 private:
  using Items = toolkit::PopUpMenu<std::size_t>;

  /// What the answer of a menu that is no longer the open one comes to:
  /// nothing.
  void Answer(const Items *asked, std::optional<std::size_t> row);

  toolkit::Application *application_;
  toolkit::Desktop *desktop_;
  Presses presses_;
  toolkit::Window *window_ = nullptr;
  /// The open menu, and the one closed last, which stays alive since its
  /// answer may be the call that closed it.
  std::unique_ptr<Items> open_;
  std::unique_ptr<Items> closed_;
};

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_MENU_VIEW_H_
