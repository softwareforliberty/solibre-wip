// The places of the home folder and the Trash's folders (files-app R8, R19,
// R20; file-libraries R1): where each place is, and which paths show the Trash.
// Pure.
#ifndef SOLIBRE_FILE_OPERATIONS_PLACES_H_
#define SOLIBRE_FILE_OPERATIONS_PLACES_H_

#include <cstddef>
#include <string>

namespace solibre::fileoperations {

/// The places of the sidebar: the home folder, then its six folders.
inline constexpr std::size_t kPlaces = 7;

/// The folders the places are of: the home folder, which a window never goes
/// above, and the Trash folder, whose `items/` and `records/` are the Trash.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the core and its views read.
struct Places {
  /// The home folder.
  std::string home;
  /// The Trash folder.
  std::string trash;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The places of a home folder `home`, whose Trash folder is `library/trash`
/// in it, as the filesystem hierarchy says. For the tests and for the Save and
/// Open windows, which never show the Trash; a program takes its Trash folder
/// from `<solibre/paths.h>` through `TrashFolder()`.
[[nodiscard]] Places PlacesOf(const std::string &home);

/// The folder of a place, which is the home folder for place 0 and for any
/// number past the last place.
[[nodiscard]] std::string PlacePath(const Places &places, std::size_t place);

/// The Trash's entries' folder, and its records' folder.
[[nodiscard]] std::string TrashItems(const Places &places);
[[nodiscard]] std::string TrashRecordsFolder(const Places &places);

/// Whether `path` shows the Trash: it is the Trash folder, its `items/`, at
/// or below its `records/`, or below its `items/`.
[[nodiscard]] bool ShowsTrash(const Places &places, const std::string &path);

/// The folder `path` shows: the Trash's `items/` for the Trash folder, its
/// `items/` and at or below its `records/`; else `path` itself.
[[nodiscard]] std::string TrashShown(const Places &places,
                                     const std::string &path);

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_PLACES_H_
