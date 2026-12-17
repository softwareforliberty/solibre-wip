// The Properties window (files-app R28, Properties window): the rows of an
// entry or folder as they were when it opened, 400 by 220, an ordinary window
// with the close button only, not resizable, which Escape and the close button
// close (toolkit-parts R16).
#ifndef SOLIBRE_FILES_PROPERTIES_WINDOW_H_
#define SOLIBRE_FILES_PROPERTIES_WINDOW_H_

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/window.h>

#include "core/texts.h"

namespace solibre::files {

class PropertiesWindow {
 public:
  /// What a window tells its owner.
  using Notify = std::function<void()>;

  /// A window of `application` for the entry at `path`, titled `title`, with
  /// `rows`. `on_closed` runs in the turn after it closes, `on_focused` when
  /// it gains the keyboard focus.
  PropertiesWindow(toolkit::Application &application, std::string path,
                   std::string title, std::vector<PropertyRow> rows,
                   Notify on_closed, Notify on_focused);
  PropertiesWindow(const PropertiesWindow &) = delete;
  PropertiesWindow &operator=(const PropertiesWindow &) = delete;
  PropertiesWindow(PropertiesWindow &&) = delete;
  PropertiesWindow &operator=(PropertiesWindow &&) = delete;
  ~PropertiesWindow();

  /// Makes the window; whether it could.
  [[nodiscard]] bool Open();
  /// Closes the window, as Escape and its close button do.
  void Close();
  /// Raises the window above the others.
  void Raise();
  /// The path of the entry it shows.
  [[nodiscard]] const std::string &Path() const { return path_; }

 private:
  void WireWindow();
  void PostClosed();

  toolkit::Application *application_;
  std::string path_;
  std::string title_;
  std::vector<PropertyRow> rows_;
  Notify on_closed_;
  Notify on_focused_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  toolkit::Window *window_ = nullptr;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_PROPERTIES_WINDOW_H_
