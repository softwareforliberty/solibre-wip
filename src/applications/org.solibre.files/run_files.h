// Files' whole run (desktop R52): the connection to the display, the windows
// and the loop, and the line each failure says, so a test can check them
// without a display or a terminal.
#ifndef SOLIBRE_FILES_RUN_FILES_H_
#define SOLIBRE_FILES_RUN_FILES_H_

#include <chrono>
#include <functional>
#include <span>
#include <string>

#include <solibre/toolkit/application.h>

#include "config_watch.h"
#include "files_main.h"

namespace solibre::files {

/// Where Files says why it failed: one line, with no newline.
using Say = std::function<void(const std::string &)>;

/// Connects `application` to the display (one that is connected already runs
/// as it is), watches the descriptors of `configs` on the loop as soon as it
/// is connected and until the run ends (config R8, R9, R10), makes Files'
/// windows on `ports`, and runs the loop. Each failure is one line to
/// `say`: `files: cannot connect to the display`, `files: cannot make the
/// window`, `files: cannot watch the <name> config` for a refused watch, which
/// leaves the app running, or, when `Run` gave a status other than 0 for a
/// cause, `files: <cause>`. A turn of 100 ms or more is said as `files: turn
/// <n> ms` (Q2). The exit status is what `Run` gave, and 1 for each failure
/// above.
[[nodiscard]] int RunFiles(toolkit::Application &application,
                           const Ports &ports,
                           std::span<const config::WatchedConfig> configs,
                           const Say &say);

/// Files' two waits on its configs (config R11): both `first` and `second`
/// wait for the one deadline `wait` after the call, then `run` runs, then both
/// wait for one new deadline `wait` after it ends so that the service takes
/// what they hold. Gives what `run` gave.
template <class First, class Second>
[[nodiscard]] int RunBetweenConfigWaits(First &first, Second &second,
                                        std::chrono::milliseconds wait,
                                        const std::function<int()> &run) {
  const auto start = std::chrono::steady_clock::now() + wait;
  first.AwaitSynced(start);
  second.AwaitSynced(start);
  const int status = run();
  const auto end = std::chrono::steady_clock::now() + wait;
  first.AwaitSynced(end);
  second.AwaitSynced(end);
  return status;
}

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_RUN_FILES_H_
