// Files as an app (desktop R53; files-app R3 to R13, R19, R20, R28, R29;
// files-whole-filesystem R8, R9): its
// windows, its menus, the operations and their one undo step, the pinned
// folders and the remembered windows. A window or a menu asks, `FilesMain`
// closes the target's fields, runs the operation and applies its outcome to
// every window the same way.
#ifndef SOLIBRE_FILES_FILES_MAIN_H_
#define SOLIBRE_FILES_FILES_MAIN_H_

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/dialog.h>

#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/operations.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include "app_undo.h"
#include "core/command.h"
#include "core/files_app.h"
#include "core/menu_state.h"
#include "core/pins.h"
#include "core/system_ports.h"
#include "core/window_records.h"
#include "files_menus.h"
#include "files_window.h"
#include "properties_window.h"

namespace solibre::files {

/// What Empty Trash…'s question answers with when `Empty Trash` is chosen.
enum class EmptyTrash : std::uint8_t { kEmpty };

/// What Files reaches the system through, and the places it starts from: each
/// of the ports outlives the app.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain references and a value that `main` gives.
// NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
struct Ports {
  fileoperations::FolderSource &folders;
  fileoperations::Clock &clock;
  fileoperations::FileSystem &files;
  fileoperations::TrashRecords &records;
  filechooser::PinStore &pins;
  WindowStore &windows;
  /// The home folder and the Trash folder, as the hierarchy standard has them.
  fileoperations::Places places;
};
// NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
// NOLINTEND(misc-non-private-member-variables-in-classes)

class FilesMain : private FilesWindow::Owner {
 public:
  /// Runs at the start of each handler (Q2); may be empty.
  using Mark = std::function<void()>;

  /// Files over a connected `application`, on `ports`.
  FilesMain(toolkit::Application &application, const Ports &ports, Mark mark);
  FilesMain(const FilesMain &) = delete;
  FilesMain &operator=(const FilesMain &) = delete;
  FilesMain(FilesMain &&) = delete;
  FilesMain &operator=(FilesMain &&) = delete;
  /// Leaves the application's `reopen` and `quit` handlers empty, as they
  /// outlive Files.
  ~FilesMain() override;

  /// Makes the menus and a window for each remembered window, and hears
  /// `reopen` and the quit; false when no window could be made.
  [[nodiscard]] bool Start();

 private:
  // FilesWindow::Owner.
  void WindowClosed(FilesWindow &window) override;
  void WindowFocused(FilesWindow &window) override;
  void WindowChanged(FilesWindow &window) override;
  void WindowCommand(FilesWindow &window, Command command) override;
  void WindowRenamed(FilesWindow &window, const std::string &folder,
                     const std::string &old_name,
                     const std::string &new_name) override;

  /// Opens a window on `record`; whether the display let it.
  bool OpenWindow(const WindowRecord &record);
  [[nodiscard]] FilesWindow *Target();
  [[nodiscard]] FilesWindow *Find(WindowId window);
  void Execute(Command command, FilesWindow *target);
  void Operate(Command command, FilesWindow &target);
  static void Navigate(Command command, FilesWindow &target);
  bool Modify(Command command, FilesWindow &target);
  void Apply(const fileoperations::Outcome &outcome, FilesWindow *target);
  void ApplyMoves(const fileoperations::Outcome &outcome);
  void PinsChanged();
  void NewFolder(FilesWindow &target);
  void ChangePin(Command command, FilesWindow &target);
  void CloseTarget();
  void ShowProperties(FilesWindow &target);
  void ShowEmptyTrash(FilesWindow &target);
  void PropertiesFocused(WindowId window);
  void ForgetProperties(WindowId window);
  void EmptyTrashAnswered(const std::optional<EmptyTrash> &answer);
  [[nodiscard]] static std::optional<std::string> PinCandidate(
      const FilesWindow &window);
  [[nodiscard]] MenuFacts FactsOf(FilesWindow *target);
  void UpdateMenus();
  void Marked() const;

  toolkit::Application *application_;
  Ports ports_;
  fileoperations::Places places_;
  Mark mark_;
  // Held by the listener on the pins as a weak reference only: the store
  // outlives Files, and a change heard after it is gone is ignored.
  std::shared_ptr<const bool> alive_ = std::make_shared<const bool>(true);
  AppUndo undo_;
  fileoperations::Operations operations_;
  Pins pins_;
  WindowRecords records_;
  FilesApp app_;
  FilesMenus menus_;
  MenuState state_;
  std::map<WindowId, std::unique_ptr<FilesWindow>> windows_;
  std::map<WindowId, std::unique_ptr<PropertiesWindow>> properties_;
  // The question of Empty Trash… while it is shown, which the toolkit owns
  // until it is answered.
  toolkit::DialogHandle empty_trash_;
  std::map<WindowId, WindowRecord> recorded_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_FILES_MAIN_H_
