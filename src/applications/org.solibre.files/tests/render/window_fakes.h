// What the tests of Files' windows share beyond the folder fakes: the services
// of a window over the fakes of the file system and the Trash, and an owner
// that keeps what its window tells it.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_WINDOW_FAKES_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_WINDOW_FAKES_H_

#include <string>
#include <vector>

#include "../core/fakes.h"
#include "browse/core/places.h"
#include "command.h"
#include "core/operations.h"
#include "fakes.h"
#include "files_window.h"

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::files::testing {

/// The services of a window: the folders and the clock the test gives, and
/// the fakes of the file system and the Trash under `Operations`.
struct WindowKit {
  WindowKit(FakeFolders &folders, FakeClock &clock)
      : operations(files, records, clock, places, undo),
        services{.folders = folders,
                 .clock = clock,
                 .files = files,
                 .operations = operations,
                 .places = places,
                 .mark = {}} {}

  fakes::FileSystem files;
  fakes::TrashRecords records;
  Places places = PlacesOf(kHome);
  fakes::OneStep undo;
  Operations operations;
  FilesWindow::Services services;
};

/// A rename a window asked its owner for.
struct RenameCall {
  std::string folder;
  std::string old_name;
  std::string new_name;
};

/// An owner that counts and keeps what its window tells it.
class KeepingOwner final : public FilesWindow::Owner {
 public:
  void WindowClosed(FilesWindow & /*window*/) override { ++closed; }
  void WindowFocused(FilesWindow & /*window*/) override { ++focused; }
  void WindowChanged(FilesWindow & /*window*/) override { ++changed; }
  void WindowCommand(FilesWindow & /*window*/, Command command) override {
    commands.push_back(command);
  }
  void WindowRenamed(FilesWindow & /*window*/, const std::string &folder,
                     const std::string &old_name,
                     const std::string &new_name) override {
    renames.push_back({folder, old_name, new_name});
  }

  int closed = 0;
  int focused = 0;
  int changed = 0;
  std::vector<Command> commands;
  std::vector<RenameCall> renames;
};

}  // namespace solibre::files::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_FILES_RENDER_WINDOW_FAKES_H_
