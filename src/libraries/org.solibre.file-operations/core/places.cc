#include <solibre/file-operations/places.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include <solibre/file-operations/path_text.h>

namespace solibre::fileoperations {

namespace {

// The folder of each place below the home folder, which is empty for home
// itself.
constexpr std::array<std::string_view, kPlaces> kFolders{
    "", "desktop", "documents", "downloads", "music", "pictures", "videos"};

constexpr std::string_view kTrashLibrary = "library/trash";
constexpr std::string_view kItems = "items";
constexpr std::string_view kRecords = "records";

}  // namespace

Places PlacesOf(const std::string &home) {
  return {.home = home, .trash = home + '/' + std::string(kTrashLibrary)};
}

std::string PlacePath(const Places &places, std::size_t place) {
  if (place >= kFolders.size() || kFolders.at(place).empty()) {
    return places.home;
  }
  return places.home + '/' + std::string(kFolders.at(place));
}

std::string TrashItems(const Places &places) {
  return places.trash + '/' + std::string(kItems);
}

std::string TrashRecordsFolder(const Places &places) {
  return places.trash + '/' + std::string(kRecords);
}

bool ShowsTrash(const Places &places, const std::string &path) {
  return path == places.trash || AtOrBelow(path, TrashItems(places)) ||
         AtOrBelow(path, TrashRecordsFolder(places));
}

std::string TrashShown(const Places &places, const std::string &path) {
  if (path == places.trash || AtOrBelow(path, TrashRecordsFolder(places))) {
    return TrashItems(places);
  }
  return path;
}

}  // namespace solibre::fileoperations
