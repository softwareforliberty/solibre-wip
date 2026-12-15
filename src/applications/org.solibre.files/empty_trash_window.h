// The Empty Trash window (files-app R10, Empty Trash window): the question
// whether to delete what the Trash holds for good, 420 by 160, with `Cancel`
// and `Empty Trash`, which Escape and the close button answer as Cancel.
#ifndef SOLIBRE_FILES_EMPTY_TRASH_WINDOW_H_
#define SOLIBRE_FILES_EMPTY_TRASH_WINDOW_H_

#include <cstddef>
#include <functional>

#include <solibre/toolkit/application.h>

#include "small_window.h"

namespace solibre::files {

class EmptyTrashWindow {
 public:
  /// A window of `application` asking about the `count` entries of the Trash.
  /// `on_confirmed` runs when `Empty Trash` is pressed, before the window
  /// closes; `on_closed` in the turn after it closes, and `on_focused` when
  /// it gains the keyboard focus.
  EmptyTrashWindow(toolkit::Application &application, std::size_t count,
                   std::function<void()> on_confirmed,
                   SmallWindow::Notify on_closed,
                   SmallWindow::Notify on_focused);

  /// Makes the window; whether it could.
  [[nodiscard]] bool Open();
  void Close() { window_.Close(); }
  void Raise() { window_.Raise(); }

 private:
  std::size_t count_;
  std::function<void()> on_confirmed_;
  SmallWindow window_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_EMPTY_TRASH_WINDOW_H_
