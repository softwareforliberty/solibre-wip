// One Files window (desktop Files window): a toolbar and title around the
// folder list (`FolderView`), built over the toolkit's public API and a
// `Browser`. A document it activates is sent through `OpenDocument`.
#ifndef SOLIBRE_FILES_FILES_WINDOW_H_
#define SOLIBRE_FILES_FILES_WINDOW_H_

#include <functional>
#include <string>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "browse/core/browser.h"
#include "browse/core/files_ports.h"
#include "browse/folder_view.h"

namespace solibre::files {

class FilesWindow {
 public:
  /// What a window tells its owner, which holds the window until the call.
  using Notify = std::function<void(FilesWindow &)>;

  /// A window of `application`, which is connected, on `home`, which `source`
  /// reads, by `clock`. The two outlive it. `on_closed` runs
  /// in the turn after the window closes, and `on_focused` when it gains the
  /// keyboard focus.
  FilesWindow(toolkit::Application &application, FolderSource &source,
              Clock &clock, const std::string &home, Notify on_closed,
              Notify on_focused);
  FilesWindow(const FilesWindow &) = delete;
  FilesWindow &operator=(const FilesWindow &) = delete;
  FilesWindow(FilesWindow &&) = delete;
  FilesWindow &operator=(FilesWindow &&) = delete;
  ~FilesWindow() = default;

  /// Makes the window and shows the home folder; whether it could.
  [[nodiscard]] bool Open();
  /// Closes the window, as its close button does.
  void Close();

 private:
  void BuildToolbar();
  // Follows the browser in the title, the window's title and the buttons.
  void ShowBrowser();

  toolkit::Application *application_;
  Notify on_closed_;
  Notify on_focused_;
  Browser browser_;
  FolderView view_;
  toolkit::Window *window_ = nullptr;
  toolkit::Label *title_ = nullptr;
  toolkit::Button *back_ = nullptr;
  toolkit::Button *forward_ = nullptr;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_FILES_WINDOW_H_
