// One Files folder window (files-app Window; R4 to R6, R14 to R18, R24, R26,
// R30, R41, R45; files-whole-filesystem R1): the sidebar and the folder list
// (`FolderView`) beside a toolbar of Back, Forward, the path bar and the filter
// field, and a status bar, over a `Browser`. The window holds its own fields
// (rename, Go to Folder, filter) and keys; what changes files, the pins or the
// menus it tells its owner, which carries it out.
#ifndef SOLIBRE_FILES_FILES_WINDOW_H_
#define SOLIBRE_FILES_FILES_WINDOW_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/search_field.h>
#include <solibre/toolkit/status_bar.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/toolbar.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/folder_view.h>
#include <solibre/file-chooser/list_selection.h>
#include <solibre/file-chooser/navigation.h>
#include <solibre/file-chooser/path_bar.h>
#include <solibre/file-operations/operations.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include "core/command.h"
#include "core/files_app.h"
#include "core/keys.h"
#include "core/menu_state.h"
#include "core/system_ports.h"

namespace solibre::files {

class FilesWindow {
 public:
  /// What a window tells its owner, which holds the window until the call.
  class Owner {
   public:
    Owner() = default;
    Owner(const Owner &) = delete;
    Owner &operator=(const Owner &) = delete;
    Owner(Owner &&) = delete;
    Owner &operator=(Owner &&) = delete;
    virtual ~Owner() = default;

    /// The window closed, in the turn after, once, however the close came.
    virtual void WindowClosed(FilesWindow &window) = 0;
    /// The window gained the keyboard focus.
    virtual void WindowFocused(FilesWindow &window) = 0;
    /// The window's folder, selection, sort or hidden setting may have
    /// changed.
    virtual void WindowChanged(FilesWindow &window) = 0;
    /// A key of the window is a command, which the owner carries out when its
    /// item is enabled.
    virtual void WindowCommand(FilesWindow &window, Command command) = 0;
    /// Enter in the rename field with a valid name that isn't the old one
    /// (R6): the field is closed already.
    virtual void WindowRenamed(FilesWindow &window, const std::string &folder,
                               const std::string &old_name,
                               const std::string &new_name) = 0;
  };

  /// What a window reads and runs through, all outliving it.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // Plain references that the owner gives.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  struct Services {
    fileoperations::FolderSource &folders;
    fileoperations::Clock &clock;
    fileoperations::Operations &operations;
    fileoperations::Places places;
    /// Runs at the start of each handler (Q2); may be empty.
    std::function<void()> mark;
  };
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  /// A window of `application`, which is connected, named `id` by its owner,
  /// showing what `start` records. The services and the owner outlive it.
  /// `on_closed`'s call comes in the turn after the window closes.
  FilesWindow(toolkit::Application &application, const Services &services,
              Owner &owner, WindowId id, const WindowRecord &start);
  FilesWindow(const FilesWindow &) = delete;
  FilesWindow &operator=(const FilesWindow &) = delete;
  FilesWindow(FilesWindow &&) = delete;
  FilesWindow &operator=(FilesWindow &&) = delete;
  ~FilesWindow();

  /// Makes the window and shows its folder; whether it could.
  [[nodiscard]] bool Open();
  /// Closes the window, as its close button does.
  void Close();
  /// Raises the window above the others.
  void Raise();
  /// The window as the owner of a dialog; none before it opens.
  [[nodiscard]] std::optional<std::reference_wrapper<toolkit::Window>>
  AsOwner();

  [[nodiscard]] WindowId Id() const { return id_; }
  [[nodiscard]] filechooser::Browser &GetBrowser() { return browser_; }
  [[nodiscard]] const filechooser::Browser &GetBrowser() const {
    return browser_;
  }
  /// The folder, sort and hidden setting as a record keeps them (R29).
  [[nodiscard]] WindowRecord Record() const;
  /// The selected entry's path and own name, and what kind it is.
  [[nodiscard]] std::optional<std::string> SelectedPath() const;
  [[nodiscard]] std::optional<std::string> SelectedName() const;
  [[nodiscard]] Selection SelectionKind() const;
  /// Whether a rename or Go to Folder field is open.
  [[nodiscard]] bool FieldOpen() const;

  /// Gives the sidebar the pinned folders and rebuilds it (R19).
  void SetPins(std::vector<std::string> pins);
  /// Reads the folder again, selecting `select` as an own refresh says.
  void Reload(const std::optional<std::string> &select);
  /// Shows the browser as it is, as after a rename of a folder (R20).
  void Refresh();
  /// Closes the rename and Go to Folder fields, renaming and going nowhere
  /// (R6, R15). Never from a handler of the field.
  void CloseFields();
  /// Starts a rename of the selected entry (R4): a field in its name's place.
  void StartRename();
  /// Puts the Go to Folder field in the path bar's place (R15).
  void OpenGoTo();
  /// Gives the filter field the focus (R30).
  void FocusFilter();
  /// Empties the filter field (R3, R11).
  void ClearFilter();
  /// Shows or leaves out hidden entries (R24).
  void ToggleHidden();
  void GoBack();
  void GoForward();
  /// Shows the folder that holds the shown one, selecting and scrolling to the
  /// shown one in it (files-whole-filesystem R7); nothing where there is none.
  void GoEnclosing();
  /// Opens the selected folder or document (R45).
  void OpenSelected();
  /// Shows `message` in place of the status bar's text until the window's
  /// next key, click or menu pick (R5).
  void SetMessage(const std::string &message);
  /// Restores the status bar's text.
  void ClearMessage();
  /// The status bar's text now.
  [[nodiscard]] std::string StatusText();

 private:
  // The rename in progress: which entry, and its field.
  struct Renaming {
    std::string folder;
    std::string old_name;
    std::string shown;
    toolkit::TextField *field = nullptr;
  };

  [[nodiscard]] bool BuildContent();
  void BuildToolbar();
  void BuildStatusBar();
  void BuildFilter(toolkit::Toolbar &bar);
  void WireView();
  void HandleKey(const toolkit::Key &key);
  void Act(KeyCommand command, const toolkit::Key &key);
  [[nodiscard]] bool FilterFocused() const;
  void ApplyRecord(const WindowRecord &record);
  // What runs at the start of a handler of the view: the turn mark, a new
  // activity and the status bar's text back.
  void ViewMark();
  void Mark() const;
  void Slow(std::uint64_t activity);
  void ShowBrowser();
  void Ended();
  void ShowStatus();
  void SyncFilter();
  void Selected();
  void TryRename(std::uint64_t serial, int attempt);
  void WireRename(toolkit::TextField &field, std::uint64_t serial);
  void CheckRename(const std::string &text);
  void CommitRename(std::uint64_t serial);
  void ForgetFields();
  // Runs `function` after the handler that asked, unless the window is closed
  // or its fields have changed since `serial`.
  void LaterIf(std::uint64_t serial, std::function<void()> function);
  void RunAfter(int delay_ms, std::function<void()> function);

  toolkit::Application *application_;
  Services services_;
  Owner *owner_;
  WindowId id_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  filechooser::ListSelection selection_;
  filechooser::Browser browser_;
  filechooser::FolderView view_;
  filechooser::PathBar path_bar_;
  filechooser::Navigation navigation_;
  toolkit::Window *window_ = nullptr;
  toolkit::Button *back_ = nullptr;
  toolkit::Button *forward_ = nullptr;
  toolkit::SearchField *filter_ = nullptr;
  toolkit::StatusBar *status_ = nullptr;
  toolkit::Label *status_text_ = nullptr;
  std::optional<Renaming> renaming_;
  std::string shown_folder_;
  std::uint64_t activity_ = 0;
  std::uint64_t field_serial_ = 0;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_FILES_WINDOW_H_
