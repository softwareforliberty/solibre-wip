#include "places.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "listing.h"

namespace solibre::files {

namespace {

// The folder of each place below the home folder, which is empty for home
// itself, and each place's display name.
constexpr std::array<std::string_view, kPlaces> kFolders{
    "", "desktop", "documents", "downloads", "music", "pictures", "videos"};
constexpr std::array<std::string_view, kPlaces> kNames{
    "Home", "Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"};

constexpr std::string_view kTrashLibrary = "library/trash";
constexpr std::string_view kItems = "items";
constexpr std::string_view kRecords = "records";

// The last segment of a path.
std::string_view LastSegment(const std::string &path) {
  return std::string_view(path).substr(path.rfind('/') + 1);
}

}  // namespace

Places PlacesOf(const std::string &home) {
  return {home, home + '/' + std::string(kTrashLibrary)};
}

bool AtOrBelow(std::string_view path, std::string_view folder) {
  if (folder.size() == 1 && folder.front() == '/') {
    return path.starts_with('/');
  }
  return path == folder ||
         (path.starts_with(folder) && path.at(folder.size()) == '/');
}

std::string PlaceName(std::size_t place) {
  return place < kNames.size() ? std::string(kNames.at(place)) : std::string();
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

std::vector<SidebarButton> SidebarButtons(const Places &places,
                                          const std::vector<std::string> &pins,
                                          bool with_trash) {
  std::vector<SidebarButton> buttons;
  for (std::size_t place = 0; place < kPlaces; ++place) {
    buttons.push_back({.label = PlaceName(place),
                       .icon = "folder",
                       .folder = PlacePath(places, place),
                       .role = SidebarButton::Role::kPlace});
  }
  for (const std::string &pin : pins) {
    if (pin.starts_with(places.home + '/') && Printable(pin) == pin) {
      buttons.push_back({.label = DisplayName(LastSegment(pin)),
                         .icon = "folder",
                         .folder = pin,
                         .role = SidebarButton::Role::kPinned});
    }
  }
  if (with_trash) {
    buttons.push_back({.label = "Trash",
                       .icon = "trash",
                       .folder = TrashItems(places),
                       .role = SidebarButton::Role::kTrash});
  }
  return buttons;
}

}  // namespace solibre::files
