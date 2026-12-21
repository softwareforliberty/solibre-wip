// The Save and Open windows of the apps that edit documents (spreadsheet R32,
// R53, text-editor Save and Open windows, toolkit-parts R41, R61): the
// toolkit's `FileChoosers` over Files' folder list.
#ifndef SOLIBRE_FILES_BROWSE_FOLDER_CHOOSER_H_
#define SOLIBRE_FILES_BROWSE_FOLDER_CHOOSER_H_

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/file_chooser.h>

#include <solibre/file-operations/ports.h>
#include "core/files_ports.h"

namespace solibre::files {

/// The windows the document layer shows to save and to open: Files' list of
/// the shown folder, with the name field of a Save and the button that answers.
class FolderChooser final : public toolkit::FileChoosers {
 public:
  /// What a window asks for the pinned folders its sidebar shows (files-app
  /// R20), each time it is shown.
  using PinsNow = std::function<std::vector<std::string>()>;

  /// Choosers in the windows of `application`, which is connected, showing
  /// the folders below `home` as `source` reads them, their icons those
  /// of the folder `icons`, and the pinned folders `pins` gives. The two
  /// outlive it, and every chooser it makes. The pinned folders are none for
  /// an app that doesn't show them.
  FolderChooser(toolkit::Application &application,
                fileoperations::FolderSource &source, std::string home,
                std::string icons, PinsNow pins);
  /// Choosers as above that show no pinned folders.
  FolderChooser(toolkit::Application &application,
                fileoperations::FolderSource &source, std::string home,
                std::string icons);

  /// A chooser that tells `answers`.
  [[nodiscard]] std::unique_ptr<toolkit::FileChooser> Make(
      toolkit::ChooserAnswers &answers) override;

  /// The windows open now, which a change of the pinned folders reaches.
  class OpenWindows;

  /// The pinned folders changed: each window open now shows the folders `pins`
  /// gives, and a window closed since is forgotten (pinned-folders R39).
  void PinsChanged();

 private:
  toolkit::Application *application_;
  fileoperations::FolderSource *source_;
  std::string home_;
  std::string icons_;
  PinsNow pins_;
  // Shared with the windows, which may outlive this.
  std::shared_ptr<OpenWindows> open_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_BROWSE_FOLDER_CHOOSER_H_
