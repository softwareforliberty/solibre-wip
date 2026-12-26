// The document layer, modeled on AppKit's `NSDocument` and
// `NSDocumentController` (spreadsheet R52, ADR 0022): an app's documents, its
// `File` and `Edit` menus, saving, and asking to save changes.
#ifndef SOLIBRE_APP_FRAMEWORK_DOCUMENT_H_
#define SOLIBRE_APP_FRAMEWORK_DOCUMENT_H_
// jscpd:ignore-start (each header names the headers it uses, as the include
// check asks)
#include <expected>
#include <functional>
#include <memory>
#include <string>

#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/export.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/app-framework/recent_store.h>
#include <solibre/file-operations/watcher.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
#include <solibre/undo/error.h>
#include <solibre/undo/undo_stack.h>
// jscpd:ignore-end

namespace solibre::appframework {

namespace detail {
struct DocumentLink;
struct DocumentBinder;
}  // namespace detail

/// One open document of an app: the app's subclass, which the
/// `DocumentController` makes with the app's factory and owns, as it owns the
/// document's window.
///
/// A document is destroyed in the turn its window closes, however it closes
/// (its close button, the display, or the app), and before the window is, so
/// nothing the document gave the window's widgets or menus outlives it. A
/// document whose `Show` the display refuses is dropped in the turn of the
/// refusal, before the alert about it is answered. When the app closes its own
/// document's window, the document is destroyed before `Close` returns, so
/// the app must not touch the document after it. A document whose `Read` or
/// `Fill` the app refuses never existed as far as the controller is
/// concerned.
class SOLIBRE_APP_FRAMEWORK_EXPORT Document {
 public:
  /// A document of `application`, which outlives it, whose undo stack takes
  /// its memory from `memory`, which outlives it too.
  explicit Document(toolkit::Application &application,
                    memory::MemoryPort &memory = memory::HeapMemory());
  Document(const Document &) = delete;
  Document &operator=(const Document &) = delete;
  Document(Document &&) = delete;
  Document &operator=(Document &&) = delete;
  virtual ~Document();

  /// Takes the bytes of a file as the document's content, staging it for the
  /// `Show` that follows, or says why not: `Refusal::kUnreadable`, `kTooBig`
  /// or `kNoMemory`. On an open document, which a reload reads again, it
  /// replaces the content the window shows (ADR 0038, file-tracking R33): a
  /// `Read` that fails leaves the content as it was, it pushes no undo step,
  /// and a refusal of the window after it returned is told with `Refused()`.
  [[nodiscard]] virtual std::expected<void, Refusal> Read(FileBytes bytes) = 0;
  /// Makes the document's window, titled `title`, holding what `Read` staged
  /// or nothing, and gives it; the error is the display's refusal. The
  /// controller then titles, raises and closes that window, and takes its
  /// close button and focus.
  [[nodiscard]] virtual std::expected<std::reference_wrapper<toolkit::Window>,
                                      toolkit::Error>
  Show(const std::string &title) = 0;
  /// The content as the chunks of the file to write.
  [[nodiscard]] virtual Chunks Write() = 0;
  /// Called once the file took what `Write` gave: the content now matches the
  /// file. Nothing by default.
  virtual void Saved() {}
  /// Ends any edit open in the window, then calls `done`, once, from the event
  /// loop and never inside this call: with true to go on with the action
  /// that waited, with false to drop it.
  virtual void Settle(std::function<void(bool done)> done) = 0;
  /// The document's undo stack (toolkit-parts R53): the fields and areas of
  /// its window join it, and the document is edited exactly while it isn't
  /// clean. The controller sets the clean mark when the file takes the
  /// document.
  [[nodiscard]] undo::UndoStack &UndoStack();
  /// Whether `Undo` has a step to undo; the stack's by default.
  [[nodiscard]] virtual bool CanUndo() const;
  /// Whether `Redo` has a step to redo; the stack's by default.
  [[nodiscard]] virtual bool CanRedo() const;
  /// Undoes the latest step: the stack's `Undo` by default. The Edit menu's
  /// items drop an error, the step staying.
  virtual std::expected<void, undo::Error> Undo();
  /// Redoes the latest step undone: the stack's `Redo` by default.
  virtual std::expected<void, undo::Error> Redo();

 protected:
  /// Tells the controller the window refused the content `Read` gave, after
  /// `Read` returned (R15, R33): No memory shows. Before the first
  /// `Accepted()` the window closes, as an open's does. Between a reload's
  /// `Read` and the next `Accepted()` the refusal is the reload's: the
  /// framework takes its step and clean mark back, and the window stays with
  /// the content it had. At any other time the window stays open, and the
  /// document is edited. An app that never calls `Accepted()` keeps the first.
  void Refused();
  /// Tells the controller the window holds what `Read` last gave (ADR 0038):
  /// a later `Refused()` is then not the reload's.
  void Accepted();

 private:
  friend struct detail::DocumentBinder;
  void StackAsked();
  std::shared_ptr<detail::DocumentLink> link_;
  std::unique_ptr<undo::UndoStack> stack_;
};

/// What the controller's alerts say that an app words, and what its Save
/// window suggests.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct DocumentOptions {
  /// The title of each alert.
  std::string alert_title = "Document";
  /// What follows the quoted file name in the alert of a read the app refused
  /// as unreadable.
  std::string unreadable = " can't be opened because this app can't read it.";
  /// What follows the quoted file name in Too big's alert.
  std::string too_big = " can't be opened because it is too big.";
  /// The name the Save window's field holds for a document with no file.
  std::string untitled_name = "Untitled";
  /// What a saved name with no `.` gains; none by default.
  std::string extension;
  /// Whether to add an `Edit` menu of Undo and Redo.
  bool edit_menu = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Makes the window of a document (R75): a window of `application` titled
/// `title`, `size` units with the least size `minimum`, holding what `build`
/// puts in it, and gives it. When `build` gives an error the window is closed
/// and that error is given, as is the display's refusal of the window.
[[nodiscard]] SOLIBRE_APP_FRAMEWORK_EXPORT
    std::expected<std::reference_wrapper<toolkit::Window>, toolkit::Error>
    ShowDocumentWindow(toolkit::Application &application,
                       const std::string &title, toolkit::Size size,
                       toolkit::Size minimum,
                       const std::function<std::expected<void, toolkit::Error>(
                           toolkit::Window &)> &build);

/// An app's open documents, over its application: the `File` menu, saving,
/// closing and quitting.
class SOLIBRE_APP_FRAMEWORK_EXPORT DocumentController {
 public:
  /// Makes one `Document` of the app.
  using MakeDocument = std::function<std::unique_ptr<Document>()>;

  /// The controller of a connected `application`, over `files`, `choosers` and
  /// `make`, which outlive it. It opens the system's file watcher itself,
  /// every document untracked when it can't be opened (file-tracking R8), and
  /// the app's recent store, `MakeRecentStore(application)` (R26).
  DocumentController(toolkit::Application &application, DocumentFiles &files,
                     FileChoosers &choosers, MakeDocument make,
                     DocumentOptions options);
  /// As above over a `watcher` and a `recent` store, which outlive it: for
  /// tests, and for an app that keeps its own.
  DocumentController(toolkit::Application &application, DocumentFiles &files,
                     FileChoosers &choosers, MakeDocument make,
                     DocumentOptions options,
                     fileoperations::FileWatcher &watcher, RecentStore &recent);
  DocumentController(const DocumentController &) = delete;
  DocumentController &operator=(const DocumentController &) = delete;
  DocumentController(DocumentController &&) = delete;
  DocumentController &operator=(DocumentController &&) = delete;
  ~DocumentController();

  /// Hears `open`, `reopen` and `quit`, adds the `File` menu, and the `Edit`
  /// menu if asked, before any menu of the app's, and starts as text-editor
  /// R19 says: one untitled document, or none when the app was started to
  /// open one. The error the display refused the first window with, when it
  /// can't be made.
  [[nodiscard]] std::expected<void, toolkit::Error> Start();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::appframework

#endif  // SOLIBRE_APP_FRAMEWORK_DOCUMENT_H_
