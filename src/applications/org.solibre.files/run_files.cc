#include "run_files.h"

#include <optional>
#include <span>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include "config_watch.h"
#include "files_main.h"
#include "turn_log.h"

namespace solibre::files {

int RunFiles(toolkit::Application &application, const Ports &ports,
             std::span<const config::WatchedConfig> configs, const Say &say) {
  // Made once the display is connected, in `start`: the watches first, so they
  // end last, after Files and the turn log, and before the configs in `main`.
  std::optional<config::ConfigWatches<toolkit::Application>> watches;
  std::optional<TurnLog> log;
  std::optional<FilesMain> files;
  return toolkit::RunApplication(
      application, "files",
      [&] {
        watches.emplace(application, "files", configs, say);
        log.emplace(application, ports.clock, say);
        files.emplace(application, ports, [&log] { log->Mark(); });
        return files->Start();
      },
      say);
}

}  // namespace solibre::files
