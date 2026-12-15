// The Properties window (files-app R28, Properties window): the rows of an
// entry or folder as they were when it opened, 400 by 220, which Escape and
// its close button close.
#ifndef SOLIBRE_FILES_PROPERTIES_WINDOW_H_
#define SOLIBRE_FILES_PROPERTIES_WINDOW_H_

#include <string>
#include <vector>

#include <solibre/toolkit/application.h>

#include "core/texts.h"
#include "small_window.h"

namespace solibre::files {

class PropertiesWindow {
 public:
  /// A window of `application` for the entry at `path`, titled `title`, with
  /// `rows`. `on_closed` runs in the turn after it closes, `on_focused` when
  /// it gains the keyboard focus.
  PropertiesWindow(toolkit::Application &application, std::string path,
                   std::string title, std::vector<PropertyRow> rows,
                   SmallWindow::Notify on_closed,
                   SmallWindow::Notify on_focused);

  /// Makes the window; whether it could.
  [[nodiscard]] bool Open();
  void Close() { window_.Close(); }
  void Raise() { window_.Raise(); }
  /// The path of the entry it shows.
  [[nodiscard]] const std::string &Path() const { return path_; }

 private:
  std::string path_;
  std::string title_;
  std::vector<PropertyRow> rows_;
  SmallWindow window_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_PROPERTIES_WINDOW_H_
