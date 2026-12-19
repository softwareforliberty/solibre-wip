// How an app runs (toolkit-parts R75): the connection, the first windows and
// the loop, and the line each failure says, which every app did alike.
#ifndef SOLIBRE_TOOLKIT_RUN_H_
#define SOLIBRE_TOOLKIT_RUN_H_

#include <functional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/export.h>

namespace solibre::toolkit {

/// Where an app says why it failed: one line, with no newline.
using Say = std::function<void(const std::string &)>;

/// Connects `application` to the display (one that is connected already runs
/// as it is), calls `start`, which makes the app's first windows and gives
/// whether it did, and runs the loop. Each failure is one line to `say`:
/// `<name>: cannot connect to the display`, `<name>: cannot make the <made>`
/// (`window` unless the caller names what its first windows are, such as the
/// desktop's `menu bar`), or, when `Run` gave a status other than 0 for a
/// cause, `<name>: <cause>`. The exit status is what `Run` gave, and 1 for
/// each failure above. `start` is not called when the connection fails.
[[nodiscard]] SOLIBRE_TOOLKIT_EXPORT int RunApplication(
    Application &application, const std::string &name,
    const std::function<bool()> &start, const Say &say,
    const std::string &made = "window");

/// Says `line` to the standard error stream, and ends it with a newline: the
/// `say` an app's `main` gives `RunApplication`.
SOLIBRE_TOOLKIT_EXPORT void SayOnStandardError(const std::string &line);

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_RUN_H_
