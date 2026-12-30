// What the tests of Files' windows share beyond the folder fakes: the services
// of a window over the fakes of the file system and the Trash, and an owner
// that keeps what its window tells it.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_WINDOW_FAKES_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_WINDOW_FAKES_H_

#include <string>
#include <vector>

#include <solibre/file-operations/operations.h>
#include <solibre/file-operations/places.h>
#include "../../../../libraries/org.solibre.file-operations/tests/support/fakes.h"
#include "../core/fakes.h"
#include "core/command.h"
#include "fakes.h"
#include "files_window.h"

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::files::testing {

/// The services of a window: the folders and the clock the test gives, and
/// the fakes of the file system and the Trash under `Operations`.
struct WindowKit {
  WindowKit(FakeFolders &folders, fileoperations::Clock &clock)
      : operations(files, records, clock, places, undo),
        services{.folders = folders,
                 .clock = clock,
                 .operations = operations,
                 .places = places,
                 .mark = {}} {}

  fileoperations::fakes::FileSystem files;
  fileoperations::fakes::TrashRecords records;
  fileoperations::Places places = fileoperations::PlacesOf(kHome);
  fileoperations::fakes::OneStep undo;
  fileoperations::Operations operations;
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
    renames.push_back(
        {.folder = folder, .old_name = old_name, .new_name = new_name});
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
