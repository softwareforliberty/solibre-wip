// Text Editor as an app (text-editor R19 to R29): its documents' session and
// what is Text Editor's own in them: the text it reads and writes, the line
// ending of its files, and its document windows.
#ifndef SOLIBRE_TEXT_EDITOR_EDITOR_MAIN_H_
#define SOLIBRE_TEXT_EDITOR_EDITOR_MAIN_H_

#include <cstddef>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/area_text.h>

#include "browse/core/files_ports.h"
#include "document_window.h"
#include "documents/core/document_ports.h"
#include "documents/document_session.h"

namespace solibre::texteditor {

/// Text Editor's main: runs its documents' session against the toolkit, as
/// the session's `DocumentKind`.
class EditorMain final : public documents::DocumentKind {
 public:
  /// Text Editor over a connected `application`, reading and writing
  /// documents through `files`, whose dialogs show the folders below `home` as
  /// `folders` reads them, with the icons of the folder `icons`. The four
  /// outlive it.
  EditorMain(toolkit::Application &application, documents::DocumentFiles &files,
             files::FolderSource &folders, std::string home, std::string icons);
  EditorMain(const EditorMain &) = delete;
  EditorMain &operator=(const EditorMain &) = delete;
  EditorMain(EditorMain &&) = delete;
  EditorMain &operator=(EditorMain &&) = delete;
  ~EditorMain() override = default;

  /// Makes the File menu, hears `open`, `reopen` and `quit`, and starts as
  /// R19 says: `opening` is whether the app was started to open a document.
  /// False when the first window can't be made.
  [[nodiscard]] bool Start(bool opening);

  [[nodiscard]] documents::OpenResult Read(const std::string &path) override;
  [[nodiscard]] documents::Shown Show(
      documents::DocId doc, const std::string &title, bool untitled,
      documents::DocumentEvents events) override;
  void Raise(documents::DocId doc) override;
  void Retitle(documents::DocId doc, const std::string &title) override;
  void Close(documents::DocId doc) override;
  [[nodiscard]] std::expected<documents::ByteChunks, documents::WriteFailure>
  Write(documents::DocId doc) override;
  void Saved(documents::DocId doc) override;
  // Text has no drag to end: the edits it hears are final.
  [[nodiscard]] std::optional<bool> EndDrag(documents::DocId doc) override;
  [[nodiscard]] bool New() override;
  void Quitting() override;
  void Settled() override;
  [[nodiscard]] std::string UnreadableText(int reason) override;

 private:
  // The text a read gave, until its document window is made.
  struct ReadBytes {
    documents::FileBytes bytes;
    std::size_t size = 0;
    Ending ending = Ending::kLf;
  };

  toolkit::Application *application_;
  documents::DocumentFiles *files_;
  // Declared first so it goes last: the windows' handlers reach it.
  documents::DocumentSession session_;
  std::map<documents::DocId, std::unique_ptr<DocumentWindow>> windows_;
  // The text of the document just written, which `Saved` makes the saved one.
  std::optional<std::pair<documents::DocId, toolkit::AreaText>> written_;
  std::optional<ReadBytes> read_;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_EDITOR_MAIN_H_
