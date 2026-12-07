// Text Editor's state (text-editor R19 to R28): its documents, which window
// last had the keyboard focus, and the dialogs and alerts shown. Each call says
// what happened and gives the effects to carry out; none touches a file or a
// window. Pure.
#ifndef SOLIBRE_TEXT_EDITOR_CORE_EDITOR_STATE_H_
#define SOLIBRE_TEXT_EDITOR_CORE_EDITOR_STATE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "document_text.h"
#include "editor_ports.h"

namespace solibre::texteditor {

/// A document, named for as long as it is open. A number is never given
/// again.
using DocId = std::uint32_t;

/// A dialog or alert, named for as long as it is shown. A number is never
/// given again.
using DialogId = std::uint32_t;

/// What the state keeps of one document.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Document {
  DocId id = 0;
  /// The file's path, or empty for a document with none.
  std::string path;
  /// The file's identity, when it has one.
  std::optional<FileId> file;
  Ending ending = Ending::kLf;
  /// The untitled number of a document with no file, from 1.
  int untitled = 0;
  bool edited = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The alerts of R22 and the rest.
enum class AlertKind : std::uint8_t {
  kNotAFile,
  kNoMemory,
  kNotText,
  kOpenFailed,
};

/// The buttons of an alert.
enum class Button : std::uint8_t { kOk };

/// Something for the views to do.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Effect {
  enum class Kind : std::uint8_t {
    /// Read and decode `path`, then tell the state with `ReadDone`.
    kRead,
    /// Make `doc`'s window, titled `name`, holding the text just read, or
    /// empty for an untitled document.
    kShowDocument,
    /// Raise `doc`'s window and give it the focus.
    kRaiseDocument,
    /// Close `doc`'s window.
    kCloseDocument,
    /// Show an alert `dialog` of `alert` for `name`; `error` is the system's
    /// for `kOpenFailed`.
    kShowAlert,
    /// Close the dialog or alert `dialog`.
    kCloseDialog,
  };

  Kind kind = Kind::kRead;
  DocId doc = 0;
  DialogId dialog = 0;
  AlertKind alert = AlertKind::kNotAFile;
  std::string path;
  std::string name;
  int error = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

using Effects = std::vector<Effect>;

/// Which of the File menu's items that act on a document window are enabled.
struct MenuState {
  bool close = false;
};

class EditorState {
 public:
  /// Text Editor has started: with `opening` false, one untitled document;
  /// with it true, none, only those it is asked to open (R19).
  [[nodiscard]] Effects Start(bool opening);
  /// `reopen`: an untitled document (R19).
  [[nodiscard]] Effects Reopen();
  /// File ▸ New: an untitled document.
  [[nodiscard]] Effects New();

  /// Text Editor is asked to open `path` (R22): it is read first.
  [[nodiscard]] static Effects Open(const std::string &path);
  /// What reading `path` gave: a document window, a raise of the one that
  /// holds the same file, or an alert.
  [[nodiscard]] Effects ReadDone(const std::string &path,
                                 const OpenResult &result);
  /// The worker refused the text of `doc`'s window (R10, R22): the window
  /// closes and No memory shows.
  [[nodiscard]] Effects TextRefused(DocId doc);

  /// `doc`'s window has the keyboard focus. A window that isn't open is
  /// ignored.
  void Focused(DocId doc);
  /// The button of the alert `dialog` was pressed.
  [[nodiscard]] Effects Pressed(DialogId dialog, Button button);
  /// The alert `dialog` was escaped, closed by its close button or Super+W:
  /// as pressing its Cancel, or its OK.
  [[nodiscard]] Effects Escaped(DialogId dialog);

  /// The document, or null when none is open with that id.
  [[nodiscard]] const Document *Find(DocId doc) const;
  /// The documents, in the order they were opened.
  [[nodiscard]] const std::vector<Document> &Documents() const {
    return documents_;
  }
  /// The title `doc`'s window has (R20), empty when it isn't open.
  [[nodiscard]] std::string Title(DocId doc) const;
  /// The document window that last had the keyboard focus, which the File
  /// menu acts on.
  [[nodiscard]] std::optional<DocId> FocusedDocument() const;
  [[nodiscard]] MenuState Menu() const;
  /// The alerts shown, as dialog ids in the order they were shown.
  [[nodiscard]] std::vector<DialogId> Alerts() const;

 private:
  struct Alert {
    DialogId dialog = 0;
    AlertKind kind = AlertKind::kNotAFile;
  };

  Effects ShowUntitled();
  Effect ShowAlert(AlertKind kind, const std::string &name, int error);
  void Remove(DocId doc);

  std::vector<Document> documents_;
  // The documents by when they last had the focus, the latest first.
  std::vector<DocId> recent_;
  std::vector<Alert> alerts_;
  DocId next_doc_ = 1;
  DialogId next_dialog_ = 1;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_CORE_EDITOR_STATE_H_
