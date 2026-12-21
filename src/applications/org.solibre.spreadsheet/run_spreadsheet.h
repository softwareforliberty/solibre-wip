// Spreadsheet's whole run (spreadsheet R25, R26, R32, R49, R51, Messages): the
// connection to the display, the document layer's controller and the loop, and
// the line each failure says, so a test can check them without a display or a
// terminal.
#ifndef SOLIBRE_SPREADSHEET_RUN_SPREADSHEET_H_
#define SOLIBRE_SPREADSHEET_RUN_SPREADSHEET_H_

// jscpd:ignore-start (a header names the headers it uses)
#include <functional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-operations/ports.h>
#include "browse/core/files_ports.h"
// jscpd:ignore-end

namespace solibre::spreadsheet {

/// Connects `application` to the display (one that is connected already runs
/// as it is), starts Spreadsheet's documents over `files` and `folders`,
/// whose Save and Open windows show the folders below `home` with the icons of
/// the folder `icons`, every sheet built in `memory`, and runs the loop. Each
/// failure is one line to `say`: `spreadsheet: cannot connect to the display`,
/// `spreadsheet: cannot make the window`, or, when `Run` gave a status other
/// than 0 for a cause, `spreadsheet: <cause>`. The exit status is what `Run`
/// gave, and 1 for each failure above.
[[nodiscard]] int RunSpreadsheet(toolkit::Application &application,
                                 toolkit::DocumentFiles &files,
                                 fileoperations::FolderSource &folders,
                                 const std::string &home,
                                 const std::string &icons,
                                 toolkit::MemoryPort &memory,
                                 const toolkit::Say &say);

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_RUN_SPREADSHEET_H_
