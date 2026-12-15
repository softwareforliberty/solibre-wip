// The document layer, modeled on AppKit's `NSDocument` and
// `NSDocumentController` (spreadsheet R52, ADR 0021): an app's documents, its
// `File` and `Edit` menus, saving, and asking to save changes.
#ifndef SOLIBRE_TOOLKIT_DOCUMENT_H_
#define SOLIBRE_TOOLKIT_DOCUMENT_H_
// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/file_chooser.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
struct DocumentLink;
struct DocumentBinder;
}  // namespace detail

/// One open document of an app: the app's subclass, which the
/// `DocumentController` makes with the app's factory and owns, as it owns the
/// document's window.
class SOLIBRE_TOOLKIT_EXPORT Document {
 public:
  Document();
  Document(const Document &) = delete;
  Document &operator=(const Document &) = delete;
  Document(Document &&) = delete;
  Document &operator=(Document &&) = delete;
  virtual ~Document();

  /// Takes the bytes of a file as the document's content, staging it for the
  /// `Show` that follows, or says why not: `Refusal::kNotText`, `kTooBig` or
  /// `kNoMemory`.
  [[nodiscard]] virtual std::expected<void, Refusal> Read(FileBytes bytes) = 0;
  /// Makes the document's window, titled `title`, holding what `Read` staged
  /// or nothing, and gives it; the error is the display's refusal. The
  /// controller then titles, raises and closes that window, and takes its
  /// close button and focus.
  [[nodiscard]] virtual std::expected<std::reference_wrapper<Window>, Error>
  Show(const std::string &title) = 0;
  /// The content as the chunks of the file to write.
  [[nodiscard]] virtual TextChunks Write() = 0;
  /// Called once the file took what `Write` gave: the content now matches the
  /// file. Nothing by default.
  virtual void Saved() {}
  /// Ends any edit open in the window, then calls `done`, once, from the event
  /// loop and never inside this call: with true to go on with the action
  /// that waited, with false to drop it.
  virtual void Settle(std::function<void(bool done)> done) = 0;
  /// Whether `Undo` has a step to undo; false by default.
  [[nodiscard]] virtual bool CanUndo() const { return false; }
  /// Whether `Redo` has a step to redo; false by default.
  [[nodiscard]] virtual bool CanRedo() const { return false; }
  /// Undoes the latest step; nothing by default.
  virtual void Undo() {}
  /// Redoes the latest step undone; nothing by default.
  virtual void Redo() {}

 protected:
  /// Tells the controller whether the content differs from the file's as last
  /// read or saved: the window's title follows.
  void SetEdited(bool edited);
  /// Tells the controller that `CanUndo` or `CanRedo` changed.
  void UndoChanged();
  /// Tells the controller the window's content is refused: No memory shows,
  /// and the window closes.
  void Refused();

 private:
  friend struct detail::DocumentBinder;
  std::shared_ptr<detail::DocumentLink> link_;
};

/// What the controller's alerts say that an app words, and what its Save
/// window suggests.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct DocumentOptions {
  /// The title of each alert.
  std::string alert_title = "Document";
  /// What follows the quoted file name in Not text's alert.
  std::string not_text = " can't be opened because it isn't UTF-8 text.";
  /// What follows the quoted file name in Too big's alert.
  std::string too_big = " can't be opened because it is too big.";
  /// The name the Save window's field holds for a document with no file.
  std::string untitled_name = "Untitled.txt";
  /// What a saved name with no `.` gains; none by default.
  std::string extension;
  /// Whether to add an `Edit` menu of Undo and Redo.
  bool edit_menu = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// An app's open documents, over its application: the `File` menu, saving,
/// closing and quitting.
class SOLIBRE_TOOLKIT_EXPORT DocumentController {
 public:
  /// Makes one `Document` of the app.
  using MakeDocument = std::function<std::unique_ptr<Document>()>;

  /// The controller of a connected `application`, over `files`, `choosers` and
  /// `make`, which outlive it.
  DocumentController(Application &application, DocumentFiles &files,
                     FileChoosers &choosers, MakeDocument make,
                     DocumentOptions options);
  DocumentController(const DocumentController &) = delete;
  DocumentController &operator=(const DocumentController &) = delete;
  DocumentController(DocumentController &&) = delete;
  DocumentController &operator=(DocumentController &&) = delete;
  ~DocumentController();

  /// Hears `open`, `reopen` and `quit`, adds the `File` menu, and the `Edit`
  /// menu if asked, before any menu of the app's, and starts as text-editor
  /// R19 says: one untitled document, or none when the app was started to
  /// open one. False when the first window can't be made.
  [[nodiscard]] bool Start();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_DOCUMENT_H_
