// Text Editor as an app (text-editor R19 to R29): its state, its views and the
// files it reads and writes, wired together. The state decides; this carries
// out each effect it gives.
#ifndef SOLIBRE_TEXT_EDITOR_EDITOR_MAIN_H_
#define SOLIBRE_TEXT_EDITOR_EDITOR_MAIN_H_

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>

#include "alert_window.h"
#include "browse/core/files_ports.h"
#include "core/editor_ports.h"
#include "core/editor_state.h"
#include "document_window.h"
#include "editor_menu.h"
#include "file_dialog.h"

namespace solibre::texteditor {

/// Text Editor's main: runs its state against the toolkit.
class EditorMain {
 public:
  /// What does the work of the pinned folders' config that is due.
  using Pump = std::function<void()>;

  /// Text Editor over a connected `application`, reading and writing
  /// documents through `files`, whose dialogs show the folders below `home` as
  /// `folders` reads them by `clock`, with the icons of the folder `icons`.
  /// As each dialog opens the editor runs `pump`, which dispatches the config
  /// `pins` reads, then reads the pinned folders for the dialog's sidebar. The
  /// six outlive it.
  EditorMain(toolkit::Application &application, DocumentFiles &files,
             files::FolderSource &folders, files::Clock &clock,
             files::PinStore &pins, Pump pump, std::string home,
             std::string icons);
  EditorMain(const EditorMain &) = delete;
  EditorMain &operator=(const EditorMain &) = delete;
  EditorMain(EditorMain &&) = delete;
  EditorMain &operator=(EditorMain &&) = delete;
  ~EditorMain() = default;

  /// Makes the File menu, hears `open`, `reopen` and `quit`, and starts as
  /// R19 says: `opening` is whether the app was started to open a document.
  /// False when the first window can't be made.
  [[nodiscard]] bool Start(bool opening);

 private:
  // The text a read gave, until its document window is made.
  struct ReadBytes {
    FileBytes bytes;
    std::size_t size = 0;
  };

  void Apply(const Effects &effects);
  // Carries out one effect, and gives what the state says of it.
  [[nodiscard]] Effects Carry(const Effect &effect);
  [[nodiscard]] Effects Read(const std::string &path);
  [[nodiscard]] Effects ShowDocument(const Effect &effect);
  [[nodiscard]] Effects ShowSave(const Effect &effect);
  [[nodiscard]] Effects ShowOpen(const Effect &effect);
  [[nodiscard]] Effects ShowAlert(const Effect &effect);
  [[nodiscard]] Effects Write(const Effect &effect);
  void Act(const Effect &effect);
  // Raises, closes or retitles the document's window, if it is still there.
  void ActOnDocument(const Effect &effect);
  void CloseDialog(DialogId dialog);
  void RaiseDialog(DialogId dialog);
  void UpdateMenu();
  // The pinned folders as the config has them now.
  [[nodiscard]] std::vector<std::string> CurrentPins();
  [[nodiscard]] FileDialog::Handlers DialogHandlers(DialogId dialog);

  toolkit::Application *application_;
  DocumentFiles *files_;
  files::FolderSource *folders_;
  files::Clock *clock_;
  files::PinStore *pins_;
  Pump pump_;
  std::string home_;
  std::string icons_;
  EditorState state_;
  EditorMenu menu_;
  std::map<DocId, std::unique_ptr<DocumentWindow>> documents_;
  std::map<DialogId, std::unique_ptr<FileDialog>> dialogs_;
  std::map<DialogId, std::unique_ptr<AlertWindow>> alerts_;
  std::optional<ReadBytes> read_;
  // The effects waiting to be carried out, and whether they are being.
  std::deque<Effect> pending_;
  bool draining_ = false;
  // Whether a window that had to be made could not be.
  bool failed_ = false;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_EDITOR_MAIN_H_
