// Spreadsheet's whole run (spreadsheet R25, R26, R32, R49, R51, Messages): the
// connection to the display, the document layer's controller and the loop, and
// the line each failure says, so a test can check them without a display or a
// terminal.
#ifndef SOLIBRE_SPREADSHEET_RUN_SPREADSHEET_H_
#define SOLIBRE_SPREADSHEET_RUN_SPREADSHEET_H_

// jscpd:ignore-start (a header names the headers it uses)
#include <functional>
#include <string>

#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include "config_watch.h"
// jscpd:ignore-end

namespace solibre::spreadsheet {

// jscpd:ignore-start (the document apps' runs take the same arguments)
/// Connects `application` to the display (one that is connected already runs
/// as it is), starts Spreadsheet's documents over `files`, whose Save and Open
/// windows `choosers` makes (app-framework R16), every sheet built in
/// `memory`, watches the descriptor of `pinned_places`, the config the
/// choosers' pinned folders are read from, on the loop as soon as it is
/// connected, and runs the loop (config R8, R10; pinned-folders R39; adoption
/// R1). Each failure is one line
/// to `say`: `spreadsheet: cannot connect to the display`, `spreadsheet:
/// cannot make the window`, `spreadsheet: cannot watch the pinned-places
/// config` for a refused watch, which leaves the app running, or, when `Run`
/// gave a status other than 0 for a cause, `spreadsheet: <cause>`. The exit
/// status is what `Run` gave, and 1 for each failure above.
[[nodiscard]] int RunSpreadsheet(toolkit::Application &application,
                                 appframework::DocumentFiles &files,
                                 appframework::FileChoosers &choosers,
                                 const config::WatchedConfig &pinned_places,
                                 memory::MemoryPort &memory,
                                 const toolkit::Say &say);
// jscpd:ignore-end

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_RUN_SPREADSHEET_H_
