// The Save and Open windows of the apps that edit documents (file-libraries
// R5; spreadsheet R32, R53, text-editor Save and Open windows, toolkit-parts
// R41, R61; app-framework R30): a chooser over the chooser's folder list.
#ifndef SOLIBRE_FILE_CHOOSER_FOLDER_CHOOSER_H_
#define SOLIBRE_FILE_CHOOSER_FOLDER_CHOOSER_H_

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/file_chooser.h>

#include <solibre/file-chooser/chooser.h>
#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>

namespace solibre::filechooser {

/// The windows open now, which a change of the pinned folders reaches. Private
/// to the library: only the chooser and its windows name it.
class OpenWindows;

/// The windows that show to save and to open: the list of the shown folder,
/// with the name field of a Save and the button that answers.
class FolderChooser final : public toolkit::FileChoosers {
 public:
  /// Choosers in the windows of `application`, which is connected, showing
  /// the folders below `home` as `source` reads them, and the pinned folders
  /// `pins` keeps, which each window reads when it opens and follows while it
  /// is open (pinned-folders R39). With no `pins` the sidebar shows none. The
  /// source and the store outlive it, and every chooser it makes.
  FolderChooser(
      toolkit::Application &application, fileoperations::FolderSource &source,
      std::string home,
      std::optional<std::reference_wrapper<PinStore>> pins = std::nullopt);

  /// A window, made but not shown, that tells `answers`, which outlives it.
  [[nodiscard]] std::unique_ptr<FileChooser> Make(ChooserAnswers &answers);

  /// The same window as the toolkit's port gives, for the document layer
  /// until it moves out of the toolkit (app-framework R8).
  [[nodiscard]] std::unique_ptr<toolkit::FileChooser> Make(
      toolkit::ChooserAnswers &answers) override;

 private:
  toolkit::Application *application_;
  fileoperations::FolderSource *source_;
  std::string home_;
  std::optional<std::reference_wrapper<PinStore>> pins_;
  // Shared with the windows, which may outlive this.
  std::shared_ptr<OpenWindows> open_;
};

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_FOLDER_CHOOSER_H_
