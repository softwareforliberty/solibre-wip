// The menu bar's window (desktop R36, Menu bar): a row of titles over a line,
// with a plain button after them that takes the presses outside a title.
#ifndef SOLIBRE_DESKTOP_BAR_VIEW_H_
#define SOLIBRE_DESKTOP_BAR_VIEW_H_

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/button.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "core/dock_model.h"

namespace solibre::desktop {

class BarView {
 public:
  /// What the bar's presses do: a press on a title, the pointer coming onto a
  /// title, and a press on the bar outside the titles.
  struct Presses {
    std::function<void(std::size_t)> title;
    std::function<void(std::size_t)> hover;
    std::function<void()> bar;
  };

  /// A bar made by `desktop`, which outlives it.
  BarView(toolkit::Desktop &desktop, Presses presses);

  /// Makes the bar's window as `model` says, or does nothing when it is made
  /// already; false when the window can't be made.
  [[nodiscard]] bool Make(const BarModel &model);
  /// Closes the window, so that `Make` makes it again.
  void Remove();
  /// Whether the window is made, and the box it was made at.
  [[nodiscard]] bool Made() const { return window_ != nullptr; }
  [[nodiscard]] const Box &MadeAt() const { return made_at_; }

  /// Shows these titles, the first of the System menu, the second of the
  /// focused app's.
  void SetTitles(const std::vector<std::string> &titles);
  /// Gives the open menu's title its own fill; none gives every title its
  /// usual one.
  void SetOpen(std::optional<std::size_t> open);
  /// The widget of a title, which a menu window is anchored to; null when
  /// there is no such title.
  [[nodiscard]] const toolkit::Widget *Title(std::size_t title) const;

 private:
  void Restyle();

  toolkit::Desktop *desktop_;
  Presses presses_;
  Box made_at_;
  toolkit::Window *window_ = nullptr;
  toolkit::Row *row_ = nullptr;
  std::vector<toolkit::Button *> titles_;
  std::optional<std::vector<std::string>> shown_;
  std::optional<std::size_t> open_;
};

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_BAR_VIEW_H_
