#include "run_spreadsheet.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/memory.h>

#include "file_chooser.h"
#include "sheet_document.h"
// jscpd:ignore-end

namespace solibre::spreadsheet {

namespace {

// What the controller's alerts say, and what its Save window suggests.
toolkit::DocumentOptions SpreadsheetOptions() {
  toolkit::DocumentOptions options;
  options.alert_title = "Spreadsheet";
  options.not_text = " can't be opened because it isn't UTF-8 text.";
  options.too_big =
      " can't be opened because it has more than 1,000 rows, more than 26 "
      "columns, or a cell over 1,024 bytes.";
  options.untitled_name = "Untitled.csv";
  options.extension = ".csv";
  options.edit_menu = true;
  return options;
}

}  // namespace

// The folder source's type comes with `file_chooser.h`, which names Files'
// ports header for it, as only a chooser and `main.cc` may.
// NOLINTBEGIN(misc-include-cleaner)
int RunSpreadsheet(toolkit::Application &application,
                   toolkit::DocumentFiles &files, files::FolderSource &folders,
                   files::Clock &clock, const std::string &home,
                   const std::string &icons, toolkit::MemoryPort &memory,
                   const Say &say) {
  // NOLINTEND(misc-include-cleaner)
  const auto connected = application.Connect();
  if (!connected && connected.error() != toolkit::Error::kAlreadyConnected) {
    say("spreadsheet: cannot connect to the display");
    return 1;
  }
  SheetFileChooser choosers(application, folders, clock, home, icons);
  toolkit::DocumentController controller(
      application, files, choosers,
      [&application, &memory] {
        return std::make_unique<SheetDocument>(application, memory);
      },
      SpreadsheetOptions());
  if (!controller.Start()) {
    say("spreadsheet: cannot make the window");
    return 1;
  }
  const int status = application.Run();
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      say("spreadsheet: " + failure);
    }
  }
  return status;
}

}  // namespace solibre::spreadsheet
