// Image Editor as an app (image-editor R16 to R19, R35 to R37): its
// documents' session and what is Image Editor's own in them: the pixels it
// reads and writes, its document windows, its menus and the New Image window.
#ifndef SOLIBRE_IMAGE_EDITOR_IMAGE_MAIN_H_
#define SOLIBRE_IMAGE_EDITOR_IMAGE_MAIN_H_

#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>

#include "browse/core/files_ports.h"
#include "core/canvas.h"
#include "core/pixels.h"
#include "document_window.h"
#include "documents/core/document_ports.h"
#include "documents/document_session.h"
#include "new_image_window.h"

namespace solibre::imageeditor {

/// Image Editor's main: runs its documents' session against the toolkit, as
/// the session's `DocumentKind`.
class ImageMain final : public documents::DocumentKind {
 public:
  /// Image Editor over a connected `application`, reading and writing
  /// documents through `files`, whose dialogs show the folders below `home`
  /// as `folders` reads them, with the icons of the folder `icons`. The four
  /// outlive it.
  ImageMain(toolkit::Application &application, documents::DocumentFiles &files,
            files::FolderSource &folders, std::string home, std::string icons);
  ImageMain(const ImageMain &) = delete;
  ImageMain &operator=(const ImageMain &) = delete;
  ImageMain(ImageMain &&) = delete;
  ImageMain &operator=(ImageMain &&) = delete;
  ~ImageMain() override = default;

  /// Makes the File, Edit and View menus, hears `open`, `reopen` and `quit`,
  /// and opens the first untitled document (R17). False when it can't.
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
  [[nodiscard]] std::optional<bool> EndDrag(documents::DocId doc) override;
  [[nodiscard]] bool New() override;
  void Quitting() override;
  void Settled() override;
  [[nodiscard]] std::string UnreadableText(int reason) override;

 private:
  [[nodiscard]] bool BuildMenus();
  void UpdateMenus();
  [[nodiscard]] DocumentWindow *Focused();
  void ShowNewImageWindow();

  toolkit::Application *application_;
  documents::DocumentFiles *files_;
  // Declared first so it goes last: the windows' handlers reach it.
  documents::DocumentSession session_;
  MallocPixels pixels_;
  std::map<documents::DocId, std::unique_ptr<DocumentWindow>> windows_;
  std::optional<documents::DocId> focused_;
  // The canvas a read gave, until its document window is made.
  std::optional<Canvas> read_;
  // The canvas the New Image window made, until its document window is made.
  std::optional<Canvas> new_;
  std::unique_ptr<NewImageWindow> new_window_;
  toolkit::MenuItem *undo_ = nullptr;
  toolkit::MenuItem *redo_ = nullptr;
  toolkit::MenuItem *clear_ = nullptr;
  std::vector<toolkit::MenuItem *> zooms_;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_IMAGE_MAIN_H_
