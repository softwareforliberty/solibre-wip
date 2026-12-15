// Files' whole run (desktop R52): the connection to the display, the windows
// and the loop, and the line each failure says, so a test can check them
// without a display or a terminal.
#ifndef SOLIBRE_FILES_RUN_FILES_H_
#define SOLIBRE_FILES_RUN_FILES_H_

#include <functional>
#include <string>

#include <solibre/toolkit/application.h>

#include "files_main.h"

namespace solibre::files {

/// Where Files says why it failed: one line, with no newline.
using Say = std::function<void(const std::string &)>;

/// Connects `application` to the display (one that is connected already runs
/// as it is), makes Files' windows on `ports`, whose config is dispatched by
/// `pump` after each edit, and runs the loop. Each failure is one line to
/// `say`: `files: cannot connect to the display`, `files: cannot make the
/// window`, or, when `Run` gave a status other than 0 for a cause, `files:
/// <cause>`. A turn of 100 ms or more is said as `files: turn <n> ms` (Q2).
/// The exit status is what `Run` gave, and 1 for each failure above.
[[nodiscard]] int RunFiles(toolkit::Application &application,
                           const Ports &ports, const FilesMain::Pump &pump,
                           const Say &say);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_RUN_FILES_H_
