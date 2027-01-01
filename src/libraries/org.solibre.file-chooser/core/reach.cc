// `Reaches`: whether a path is inside what a file chooser's reach covers.
#include <solibre/file-chooser/reach.h>

#include <string>

#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>

namespace solibre::filechooser {

bool Reaches(Reach reach, const fileoperations::Places &places,
             const std::string &path) {
  if (!fileoperations::IsRootOrPlain(path)) {
    return false;
  }
  if (reach.extent == Extent::kHome &&
      !fileoperations::AtOrBelow(path, places.home)) {
    return false;
  }
  return reach.with_trash || !fileoperations::AtOrBelow(path, places.trash);
}

}  // namespace solibre::filechooser
