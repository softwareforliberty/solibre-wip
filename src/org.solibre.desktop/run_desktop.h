// The desktop's whole run (desktop R31): the connection to the display, the
// views and the loop, and the line each failure says, so a test can check
// them without a display or a terminal.
#ifndef SOLIBRE_DESKTOP_RUN_DESKTOP_H_
#define SOLIBRE_DESKTOP_RUN_DESKTOP_H_

#include <functional>
#include <string>

#include <solibre/toolkit/application.h>

#include "core/about_content.h"

namespace solibre::desktop {

/// Where the desktop says why it failed: one line, with no newline.
using Say = std::function<void(const std::string &)>;

/// Connects `application` to the display (one that is connected already runs
/// as it is), makes the desktop's views for the system `info` describes, and
/// runs the loop. Each failure is one line to `say`: `desktop: cannot connect
/// to the display`, `desktop: cannot make the menu bar`, or, when `Run` gave a
/// status other than 0 for a cause, `desktop: <cause>`. The exit status is
/// what `Run` gave, and 1 for each failure above.
[[nodiscard]] int RunDesktop(toolkit::Application &application,
                             const SystemInfo &info, const Say &say);

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_RUN_DESKTOP_H_
