// Spreadsheet's Save and Open windows (spreadsheet R32, R53): the toolkit's
// `FileChoosers` over Files' folder list, as Text Editor's Save and Open
// windows are, until `org.solibre.file-chooser` makes them for every app.
#ifndef SOLIBRE_SPREADSHEET_FILE_CHOOSER_H_
#define SOLIBRE_SPREADSHEET_FILE_CHOOSER_H_

#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/file_chooser.h>

#include "browse/core/files_ports.h"

namespace solibre::spreadsheet {

/// The windows the document layer shows to save and to open: Files' list of
/// the shown folder, with the name field of a Save and the button that answers.
class SheetFileChooser final : public toolkit::FileChoosers {
 public:
  /// Choosers in the windows of `application`, which is connected, showing
  /// the folders below `home` as `source` reads them, with `clock` for the
  /// list's double clicks, their icons those of the folder `icons`. The four
  /// outlive it, and every chooser it makes.
  SheetFileChooser(toolkit::Application &application,
                   files::FolderSource &source, files::Clock &clock,
                   std::string home, std::string icons);

  /// A chooser that tells `answers`.
  [[nodiscard]] std::unique_ptr<toolkit::FileChooser> Make(
      toolkit::ChooserAnswers &answers) override;

 private:
  toolkit::Application *application_;
  files::FolderSource *source_;
  files::Clock *clock_;
  std::string home_;
  std::string icons_;
};

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_FILE_CHOOSER_H_
