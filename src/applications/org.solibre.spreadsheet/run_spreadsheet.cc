#include "run_spreadsheet.h"
#include <solibre/file-operations/ports.h>

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include "browse/folder_chooser.h"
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

int RunSpreadsheet(toolkit::Application &application,
                   toolkit::DocumentFiles &files,
                   fileoperations::FolderSource &folders,
                   const std::string &home, const std::string &icons,
                   toolkit::MemoryPort &memory, const toolkit::Say &say) {
  files::FolderChooser choosers(application, folders, home, icons);
  toolkit::DocumentController controller(
      application, files, choosers,
      [&application, &memory] {
        return std::make_unique<SheetDocument>(application, memory);
      },
      SpreadsheetOptions());
  return toolkit::RunApplication(
      application, "spreadsheet",
      [&controller] { return controller.Start().has_value(); }, say);
}

}  // namespace solibre::spreadsheet
