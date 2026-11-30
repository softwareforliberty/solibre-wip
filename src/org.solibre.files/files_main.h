// Files as an app (desktop R53): its windows, up to 8, its `File` menu, and
// what it does at its start and on `reopen`.
#ifndef SOLIBRE_FILES_FILES_MAIN_H_
#define SOLIBRE_FILES_FILES_MAIN_H_

#include <map>
#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>

#include "core/files_app.h"
#include "core/files_ports.h"
#include "files_window.h"

namespace solibre::files {

class FilesMain {
 public:
  /// Files over a connected `application`, whose windows show `home` as
  /// `source` reads it, with the time of `clock`. The three outlive it.
  FilesMain(toolkit::Application &application, FolderSource &source,
            Clock &clock, std::string home);
  FilesMain(const FilesMain &) = delete;
  FilesMain &operator=(const FilesMain &) = delete;
  FilesMain(FilesMain &&) = delete;
  FilesMain &operator=(FilesMain &&) = delete;
  ~FilesMain() = default;

  /// Makes the `File` menu and the first window, and hears `reopen`; false
  /// when the first window can't be made.
  [[nodiscard]] bool Start();

 private:
  /// Opens a window on the home folder; whether the display let it.
  bool NewWindow();
  void CloseTarget();
  void Forget(WindowId window);
  void UpdateMenu();

  toolkit::Application *application_;
  FolderSource *source_;
  Clock *clock_;
  std::string home_;
  FilesApp app_;
  std::map<WindowId, std::unique_ptr<FilesWindow>> windows_;
  toolkit::MenuItem *close_item_ = nullptr;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_FILES_MAIN_H_
