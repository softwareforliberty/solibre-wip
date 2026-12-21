#include <solibre/file-operations/trash.h>

#include <cstddef>
#include <string>

#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>

namespace solibre::fileoperations {

bool IsProtected(const Places &places, const std::string &path) {
  // The place folders are places 1 to 6; place 0 is the home folder itself.
  for (std::size_t place = 1; place < kPlaces; ++place) {
    if (path == PlacePath(places, place)) {
      return true;
    }
  }
  // The folders of the Trash folder's path: the library and the home folder
  // above it, and the Trash folder.
  return AtOrBelow(places.trash, path);
}

bool ValidOrigin(const Places &places, const std::string &origin) {
  return origin.size() <= kMostOriginBytes &&
         origin.starts_with(places.home + '/') &&
         !AtOrBelow(origin, places.trash) && IsPlain(origin);
}

bool IsTrashEntry(const Places &places, const std::string &path) {
  return Parent(path) == TrashItems(places);
}

}  // namespace solibre::fileoperations
