// A world of fakes for the tests of Files' operations: a home folder with its
// place folders, the fakes of the ports, and the operations over them.
#ifndef SOLIBRE_FILES_TESTS_CORE_WORLD_H_
#define SOLIBRE_FILES_TESTS_CORE_WORLD_H_

#include <cstddef>
#include <string>

#include "browse/core/places.h"
#include "core/operations.h"
#include "fakes.h"

namespace solibre::files::fakes {

inline const std::string kHome = "/users/user";
inline const std::string kLibrary = kHome + "/library";
inline const std::string kTrashFolder = kLibrary + "/trash";
inline const std::string kItems = kTrashFolder + "/items";
inline const std::string kRecords = kTrashFolder + "/records";

/// The fakes and the operations over them, in a home folder that holds its
/// place folders and `library`.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A test reads and sets every part of the world.
struct World {
  World() {
    files.AddFolders(kLibrary);
    for (std::size_t place = 1; place < kPlaces; ++place) {
      files.AddFolders(PlacePath(places, place));
    }
  }

  /// The path of the entry `name` in the home folder.
  [[nodiscard]] static std::string InHome(const std::string &name) {
    return kHome + "/" + name;
  }

  Places places = PlacesOf(kHome);
  FileSystem files;
  TrashRecords records;
  Clock clock;
  OneStep undo;
  Operations operations{files, records, clock, places, undo};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::files::fakes

#endif  // SOLIBRE_FILES_TESTS_CORE_WORLD_H_
