// The app framework's Save and Open windows over the file-chooser library
// (app-framework R10): the port's choosers, each a window of the library's
// `FolderChooser` that answers in the port's types. Private to the library.
#ifndef SOLIBRE_APP_FRAMEWORK_API_CHOOSER_BRIDGE_H_
#define SOLIBRE_APP_FRAMEWORK_API_CHOOSER_BRIDGE_H_

#include <memory>
#include <string>

#include <solibre/app-framework/file_chooser.h>
#include <solibre/app-framework/save_and_open.h>
#include <solibre/toolkit/application.h>

#include <solibre/file-chooser/folder_chooser.h>
#include <solibre/file-operations/ports.h>

namespace solibre::appframework::detail {

/// The port's `FileChoosers` over a `FolderChooser`.
class ChooserBridge final : public FileChoosers {
 public:
  /// Choosers in the windows of `application`, showing the folders below
  /// `home` as `source` reads them, and the folders `pins` holds. `owned` is
  /// the source when the bridge is to keep it alive, else none; either way
  /// the source outlives the choosers.
  ChooserBridge(toolkit::Application &application,
                std::unique_ptr<fileoperations::FolderSource> owned,
                fileoperations::FolderSource &source, std::string home,
                Pins pins);

  [[nodiscard]] std::unique_ptr<FileChooser> Make(
      ChooserAnswers &answers) override;

 private:
  // Declared first: the folder chooser reads it, so it goes last.
  std::unique_ptr<fileoperations::FolderSource> owned_;
  filechooser::FolderChooser choosers_;
};

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_API_CHOOSER_BRIDGE_H_
