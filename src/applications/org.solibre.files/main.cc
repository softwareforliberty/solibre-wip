// Files (desktop R52; files-app R29): the user's folders as a file manager.
// It reads its two configs, connects through the toolkit, opens the windows
// it remembers and runs the event loop until it quits, then writes what the
// config service has not yet got.
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>

#include "browse/core/places.h"
#include "browse/sys/folders.h"
#include "browse/sys/pins_config.h"
#include "files_main.h"
#include "run_files.h"
#include "sys/file_system.h"
#include "sys/trash_records.h"
#include "sys/windows_config.h"

namespace {

// How long Files waits for its configs at its start, and for the service to
// take what they hold after the loop ends, in milliseconds.
constexpr double kAwaitMs = 1000;

}  // namespace

int main() {
  using solibre::files::ConfigPins;
  using solibre::files::ConfigWindows;
  solibre::toolkit::Application application;
  solibre::files::SysFolders folders;
  solibre::files::SysClock clock;
  solibre::files::SysFileSystem files;
  const solibre::files::Places places{solibre::files::HomeFolder(),
                                      solibre::files::TrashFolder()};
  solibre::files::SysTrashRecords records(
      solibre::files::TrashRecordsFolder(places));
  ConfigPins pins = ConfigPins::Open();
  ConfigWindows windows = ConfigWindows::Open();
  // Both configs wait for the one deadline, a second after they opened.
  const double deadline = ConfigPins::NowMs() + kAwaitMs;
  pins.AwaitFirst(deadline);
  windows.AwaitFirst(deadline);
  const int status = solibre::files::RunFiles(
      application,
      solibre::files::Ports{.folders = folders,
                            .clock = clock,
                            .files = files,
                            .records = records,
                            .pins = pins,
                            .windows = windows,
                            .places = places},
      [&pins, &windows] {
        pins.Dispatch();
        windows.Dispatch();
        return pins.Synced() && windows.Synced();
      },
      [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
  const double end = ConfigPins::NowMs() + kAwaitMs;
  pins.Flush(end);
  windows.Flush(end);
  return status;
}
