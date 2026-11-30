// The dock's window (desktop R36, R37, Dock): a row of tiles, one for each
// found app, each a button with its app's icon.
#ifndef SOLIBRE_DESKTOP_DOCK_VIEW_H_
#define SOLIBRE_DESKTOP_DOCK_VIEW_H_

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/window.h>

#include "core/dock_model.h"

namespace solibre::desktop {

class DockView {
 public:
  /// A dock made by `desktop` and `application`, which outlive it, whose
  /// tiles fall back on the `app` icon of `own_bundle`; `pressed` hears a
  /// press on a tile.
  DockView(toolkit::Application &application, toolkit::Desktop &desktop,
           std::string own_bundle, std::function<void(std::size_t)> pressed);

  /// Makes the dock's window as `model` says, or only restyles its tiles when
  /// it is made already; false when the window can't be made.
  [[nodiscard]] bool Make(const DockModel &model);
  /// Fills each tile as its background says (R37).
  void Style(const DockModel &model);
  /// Closes the window, so that `Make` makes it again.
  void Remove();
  /// Whether the window is made, and the box it was made at.
  [[nodiscard]] bool Made() const { return window_ != nullptr; }
  [[nodiscard]] const Box &MadeAt() const { return made_at_; }

 private:
  toolkit::Application *application_;
  toolkit::Desktop *desktop_;
  std::string own_bundle_;
  std::function<void(std::size_t)> pressed_;
  Box made_at_;
  toolkit::Window *window_ = nullptr;
  std::vector<toolkit::Button *> tiles_;
};

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_DOCK_VIEW_H_
