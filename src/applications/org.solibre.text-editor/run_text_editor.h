// Text Editor's whole run (text-editor R29): the connection to the display,
// the windows and the loop, and the line each failure says, so a test can
// check them without a display or a terminal.
#ifndef SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_
#define SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_

// jscpd:ignore-start (a header names the headers it uses)
#include <string>

#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include "config_watch.h"
// jscpd:ignore-end

namespace solibre::texteditor {

/// Connects `application` to the display (one that is connected already runs
/// as it is), starts Text Editor over `files`, whose Save and Open windows
/// `choosers` makes (app-framework R16), every document's undo steps held in
/// `memory`, watches the descriptor of `pinned_places`, the config the
/// choosers' pinned folders are read from, on the loop as soon as it is
/// connected, and runs the loop (config R8, R10; pinned-folders R39). Each
/// failure is one line to `say`: `text-editor: cannot connect to the display`,
/// `text-editor: cannot make the window`, `text-editor: cannot watch the
/// pinned-places config` for a refused watch, which leaves the app running, or,
/// when `Run` gave a status other than 0 for a cause, `text-editor: <cause>`.
/// The exit status is what `Run` gave, and 1 for each failure above.
[[nodiscard]] int RunTextEditor(toolkit::Application &application,
                                appframework::DocumentFiles &files,
                                appframework::FileChoosers &choosers,
                                const config::WatchedConfig &pinned_places,
                                memory::MemoryPort &memory,
                                const toolkit::Say &say);

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_
