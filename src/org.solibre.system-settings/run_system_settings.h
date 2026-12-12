// System Settings' whole run (system-settings R16, R17, R19): the connection to
// the display, the window and the loop, and the line each failure says, so a
// test can check them without a display or a terminal.
#ifndef SOLIBRE_SYSTEM_SETTINGS_RUN_SYSTEM_SETTINGS_H_
#define SOLIBRE_SYSTEM_SETTINGS_RUN_SYSTEM_SETTINGS_H_

#include <solibre/toolkit/application.h>

#include "settings_window.h"

namespace solibre::systemsettings {

/// Connects `application` to the display (one that is connected already runs
/// as it is), shows the Settings window, has `reopen` show it again when none
/// is open, and runs the loop. Each failure is one line to `say`:
/// `system-settings: cannot connect to the display`, `system-settings: cannot
/// make the window`, or, when `Run` gave a status other than 0 for a cause,
/// `system-settings: <cause>`. The exit status is what `Run` gave, and 1 for
/// each failure above.
[[nodiscard]] int RunSystemSettings(toolkit::Application &application,
                                    const Say &say);

}  // namespace solibre::systemsettings

#endif  // SOLIBRE_SYSTEM_SETTINGS_RUN_SYSTEM_SETTINGS_H_
