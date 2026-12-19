#include "run_files.h"

#include <optional>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include "files_main.h"
#include "turn_log.h"

namespace solibre::files {

int RunFiles(toolkit::Application &application, const Ports &ports,
             const FilesMain::Pump &pump, const Say &say) {
  // Made once the display is connected, in `start`, and gone in this order.
  std::optional<TurnLog> log;
  std::optional<FilesMain> files;
  return toolkit::RunApplication(
      application, "files",
      [&] {
        log.emplace(application, ports.clock, say);
        files.emplace(application, ports, pump, [&log] { log->Mark(); });
        return files->Start();
      },
      say);
}

}  // namespace solibre::files
