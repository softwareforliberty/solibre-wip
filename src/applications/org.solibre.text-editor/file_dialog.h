// The Save and Open windows (text-editor R25, R26, Save and Open windows):
// Files' folder list in a window, with the name field of a Save and the button
// that answers it.
#ifndef SOLIBRE_TEXT_EDITOR_FILE_DIALOG_H_
#define SOLIBRE_TEXT_EDITOR_FILE_DIALOG_H_

#include <functional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/window.h>

#include "browse/core/browser.h"
#include "browse/core/files_ports.h"
#include "browse/core/list_keys.h"
#include "browse/folder_view.h"
#include "browse/path_bar.h"

namespace solibre::texteditor {

/// A Save or an Open window. It holds Files' list of the shown folder, as
/// Files shows it, and tells its owner what was chosen. Destroy it only after
/// `on_closed`: the widgets of the closed window are destroyed at the end of
/// the turn, which may still call into it.
class FileDialog {
 public:
  /// What a dialog tells its owner, each on the thread of the event loop.
  struct Handlers {
    /// Save was pressed: the shown folder and the name in the field.
    std::function<void(const std::string &folder, const std::string &name)>
        on_save;
    /// Open was pressed, or a document of the list was opened: its path.
    std::function<void(const std::string &path)> on_open;
    /// Cancel, Escape, the close button or Super+W: the dialog stays until
    /// the owner closes it.
    std::function<void()> on_escaped;
    /// In the turn after `Close`, when the owner may destroy the dialog.
    std::function<void()> on_closed;
  };

  /// A dialog in the windows of `application`, which is connected, showing the
  /// folders below `home` as `source` reads them, by `clock`, its icons those
  /// of the folder `icons`. The four outlive it.
  FileDialog(toolkit::Application &application, files::FolderSource &source,
             files::Clock &clock, std::string home, std::string icons,
             Handlers handlers);
  FileDialog(const FileDialog &) = delete;
  FileDialog &operator=(const FileDialog &) = delete;
  FileDialog(FileDialog &&) = delete;
  FileDialog &operator=(FileDialog &&) = delete;
  ~FileDialog() = default;

  /// Makes a Save window whose field holds `name`, its sidebar showing the
  /// `pins` as pinned folders (files-app R20). The list begins in `folder`
  /// when that isn't empty, else in the folder of `path` when that is below
  /// the home folder, else in `documents`. False when the display refuses the
  /// window.
  [[nodiscard]] bool OpenSave(const std::string &name,
                              const std::string &folder,
                              const std::string &path,
                              std::vector<std::string> pins = {});
  /// Makes an Open window, its list beginning as a Save window's does.
  [[nodiscard]] bool OpenOpen(const std::string &folder,
                              const std::string &path,
                              std::vector<std::string> pins = {});
  /// Raises the window and gives it the focus.
  void Raise();
  /// Closes the window at the end of the turn, and tells `on_closed` after.
  void Close();

 private:
  [[nodiscard]] bool Open(bool save, const std::string &name,
                          const std::string &folder, const std::string &path,
                          std::vector<std::string> pins);
  void WatchWindow();
  // The keys of the Open window's list: the search, Home, End and the pages
  // (files-app R16, R17).
  void ListKey(const toolkit::Key &key);
  [[nodiscard]] bool BuildList(toolkit::Container &column);
  void BuildNameRow(toolkit::Container &column, const std::string &name);
  void BuildButtons(toolkit::Container &column, bool save);
  void ShowStart(const std::string &folder, const std::string &path);
  // Enables the answering button as the name or the selection allows.
  void UpdateAction();
  void Press();

  toolkit::Application *application_;
  std::string home_;
  files::ModifierKeys modifiers_;
  Handlers handlers_;
  files::Browser browser_;
  files::FolderView view_;
  files::PathBar bar_;
  toolkit::Window *window_ = nullptr;
  toolkit::TextField *field_ = nullptr;
  toolkit::Button *action_ = nullptr;
  bool save_ = false;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_FILE_DIALOG_H_
