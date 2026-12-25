#include "run_spreadsheet.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <array>
#include <memory>
#include <optional>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include "config_watch.h"
#include "sheet_document.h"
// jscpd:ignore-end

namespace solibre::spreadsheet {

namespace {

// What the controller's alerts say, and what its Save window suggests.
appframework::DocumentOptions SpreadsheetOptions() {
  appframework::DocumentOptions options;
  options.alert_title = "Spreadsheet";
  options.unreadable = " can't be opened because it isn't UTF-8 text.";
  options.too_big =
      " can't be opened because it has more than 1,000 rows, more than 26 "
      "columns, or a cell over 1,024 bytes.";
  options.untitled_name = "Untitled.csv";
  options.extension = ".csv";
  options.edit_menu = true;
  return options;
}

}  // namespace

// jscpd:ignore-start (a definition repeats its declaration, and the document
// apps' runs make the same chooser and watch, as Text Editor's does)
int RunSpreadsheet(toolkit::Application &application,
                   appframework::DocumentFiles &files,
                   appframework::FileChoosers &choosers,
                   const config::WatchedConfig &pinned_places,
                   memory::MemoryPort &memory, const toolkit::Say &say) {
  appframework::DocumentController controller(
      application, files, choosers,
      [&application, &memory] {
        return std::make_unique<SheetDocument>(application, memory);
      },
      SpreadsheetOptions());
  // Made once the display is connected, in `start`, and gone when the run ends.
  std::optional<config::ConfigWatches<toolkit::Application>> watches;
  return toolkit::RunApplication(
      application, "spreadsheet",
      [&application, &watches, &pinned_places, &say, &controller] {
        watches.emplace(application, "spreadsheet",
                        std::array<config::WatchedConfig, 1>{pinned_places},
                        say);
        return controller.Start().has_value();
      },
      say);
}
// jscpd:ignore-end

}  // namespace solibre::spreadsheet
