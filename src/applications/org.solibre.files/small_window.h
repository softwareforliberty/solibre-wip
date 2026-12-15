// What Files' two small windows, Properties and Empty Trash, share: an
// ordinary window with a card's column, which Escape and the close button
// close, and whose owner is told of its focus and its close.
#ifndef SOLIBRE_FILES_SMALL_WINDOW_H_
#define SOLIBRE_FILES_SMALL_WINDOW_H_

#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

namespace solibre::files {

class SmallWindow {
 public:
  /// What a window tells its owner.
  using Notify = std::function<void()>;
  /// Fills the card's column.
  using Build = std::function<void(toolkit::Column &)>;

  /// A window of `application`, which is connected and outlives it.
  /// `on_closed` runs in the turn after the window closes, once, and
  /// `on_focused` when it gains the keyboard focus.
  SmallWindow(toolkit::Application &application, Notify on_closed,
              Notify on_focused);
  SmallWindow(const SmallWindow &) = delete;
  SmallWindow &operator=(const SmallWindow &) = delete;
  SmallWindow(SmallWindow &&) = delete;
  SmallWindow &operator=(SmallWindow &&) = delete;
  ~SmallWindow();

  /// Makes the window, `size` in units and not resizable, with a card column
  /// that `build` fills; whether it could.
  [[nodiscard]] bool Open(const std::string &title, toolkit::Size size,
                          const Build &build);
  /// Closes the window, as Escape and its close button do.
  void Close();
  /// Raises the window above the others.
  void Raise();

 private:
  void WireWindow();
  void PostClosed();

  toolkit::Application *application_;
  Notify on_closed_;
  Notify on_focused_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  toolkit::Window *window_ = nullptr;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SMALL_WINDOW_H_
