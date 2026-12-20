// Files (desktop R52; files-app R29): the user's folders as a file manager.
// It reads its two configs, connects through the toolkit, opens the windows
// it remembers and runs the event loop until it quits, then writes what the
// config service has not yet got.
#include <array>
#include <chrono>
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>

#include "browse/core/places.h"
#include "browse/sys/folders.h"
#include "browse/sys/pins_config.h"
#include "config_watch.h"
#include "files_main.h"
#include "run_files.h"
#include "sys/file_system.h"
#include "sys/trash_records.h"
#include "sys/windows_config.h"

namespace {

// How long Files waits for its configs at its start, and for the service to
// take what they hold after the loop ends.
constexpr std::chrono::seconds kAwait{1};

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
  const auto deadline = std::chrono::steady_clock::now() + kAwait;
  pins.AwaitSynced(deadline);
  windows.AwaitSynced(deadline);
  const int status = solibre::files::RunFiles(
      application,
      solibre::files::Ports{.folders = folders,
                            .clock = clock,
                            .files = files,
                            .records = records,
                            .pins = pins,
                            .windows = windows,
                            .places = places},
      std::array<solibre::config::WatchedConfig, 2>{
          {{.name = "sidebar",
            .descriptor = pins.EventFd(),
            .dispatch = [&pins] { pins.Dispatch(); }},
           {.name = "windows",
            .descriptor = windows.EventFd(),
            .dispatch = [&windows] { windows.Dispatch(); }}}},
      [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
  // The service takes what the configs hold, for at most a second more.
  const auto end = std::chrono::steady_clock::now() + kAwait;
  pins.AwaitSynced(end);
  windows.AwaitSynced(end);
  return status;
}
