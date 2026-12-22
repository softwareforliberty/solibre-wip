// Text Editor's whole run (text-editor R29): the connection to the display,
// the windows and the loop, and the line each failure says, so a test can
// check them without a display or a terminal.
#ifndef SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_
#define SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_

// jscpd:ignore-start (a header names the headers it uses)
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>
#include "config_watch.h"
// jscpd:ignore-end

namespace solibre::texteditor {

/// Connects `application` to the display (one that is connected already runs
/// as it is), starts Text Editor over `files` and `folders`,
/// whose Save and Open windows show the folders below `home` with the icons of
/// the folder `icons` and the pinned folders `pins` holds, which they follow
/// while they are open, every document's undo steps held in `memory`, watches
/// the descriptor of `pinned_places`, the config `pins` reads, on the loop as
/// soon as it is connected, and runs the loop (config R8, R10; pinned-folders
/// R39). Each failure is one line to `say`: `text-editor: cannot connect to
/// the display`, `text-editor: cannot make the window`, `text-editor: cannot
/// watch the pinned-places config` for a refused watch, which
/// leaves the app running, or, when `Run` gave a status other than 0 for a
/// cause, `text-editor: <cause>`. The exit status is what `Run`
/// gave, and 1 for each failure above.
[[nodiscard]] int RunTextEditor(
    toolkit::Application &application, toolkit::DocumentFiles &files,
    fileoperations::FolderSource &folders, filechooser::PinStore &pins,
    const config::WatchedConfig &pinned_places, const std::string &home,
    const std::string &icons, toolkit::MemoryPort &memory,
    const toolkit::Say &say);

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_
