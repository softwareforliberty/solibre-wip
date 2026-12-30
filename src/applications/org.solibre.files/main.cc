// Files (desktop R52; files-app R29): the user's folders as a file manager.
// It opens the pinned folders and reads its windows config, connects through
// the toolkit, opens the windows it remembers and runs the event loop until it
// quits, then writes what the config service has not yet got.
#include <array>
#include <chrono>
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>

#include <solibre/file-operations/places.h>
#include <solibre/file-operations/system.h>
#include "config_watch.h"
#include "file_chooser/pinned_places_store.h"
#include "files_main.h"
#include "run_files.h"
#include "sys/windows_config.h"

namespace {

// How long Files waits for its configs at its start, and for the service to
// take what they hold after the loop ends.
constexpr std::chrono::milliseconds kAwait{1000};

}  // namespace

int main() {
  using solibre::files::ConfigWindows;
  using solibre::pinned_places::PinnedPlacesStore;
  solibre::toolkit::Application application;
  solibre::fileoperations::SysFolders folders;
  solibre::fileoperations::SysClock clock;
  solibre::fileoperations::SysFileSystem files;
  const solibre::fileoperations::Places places{
      .home = solibre::fileoperations::HomeFolder(),
      .trash = solibre::fileoperations::TrashFolder()};
  solibre::fileoperations::SysTrashRecords records(
      solibre::fileoperations::TrashRecordsFolder(places));
  PinnedPlacesStore pins = PinnedPlacesStore::Open("files: ");
  ConfigWindows windows = ConfigWindows::Open();
  // The pinned folders and the windows config wait for one deadline a second
  // after they opened, and for another, after the loop ends, while the
  // services take what they hold.
  return solibre::files::RunBetweenConfigWaits(pins, windows, kAwait, [&] {
    return solibre::files::RunFiles(
        application,
        solibre::files::Ports{.folders = folders,
                              .clock = clock,
                              .files = files,
                              .records = records,
                              .pins = pins,
                              .windows = windows,
                              .places = places},
        std::array<solibre::config::WatchedConfig, 2>{
            {{.name = "pinned-places",
              .descriptor = pins.EventFd(),
              .dispatch = [&pins] { pins.Dispatch(); }},
             {.name = "windows",
              .descriptor = windows.EventFd(),
              .dispatch = [&windows] { windows.Dispatch(); }}}},
        [](const std::string &line) {
          std::fputs((line + "\n").c_str(), stderr);
        });
  });
}
