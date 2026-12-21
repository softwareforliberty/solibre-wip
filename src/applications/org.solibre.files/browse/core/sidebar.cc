#include "sidebar.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/places.h>

namespace solibre::files {

namespace {

// Each place's display name.
constexpr std::array<std::string_view, fileoperations::kPlaces> kNames{
    "Home", "Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"};

// The last segment of a path.
std::string_view LastSegment(const std::string &path) {
  return std::string_view(path).substr(path.rfind('/') + 1);
}

}  // namespace

std::string PlaceName(std::size_t place) {
  return place < kNames.size() ? std::string(kNames.at(place)) : std::string();
}

std::vector<SidebarButton> SidebarButtons(const fileoperations::Places &places,
                                          const std::vector<std::string> &pins,
                                          bool with_trash) {
  std::vector<SidebarButton> buttons;
  for (std::size_t place = 0; place < fileoperations::kPlaces; ++place) {
    buttons.push_back({.label = PlaceName(place),
                       .icon = "folder",
                       .folder = fileoperations::PlacePath(places, place),
                       .role = SidebarButton::Role::kPlace});
  }
  for (const std::string &pin : pins) {
    if (pin.starts_with(places.home + '/') &&
        fileoperations::Printable(pin) == pin) {
      buttons.push_back({.label = fileoperations::DisplayName(LastSegment(pin)),
                         .icon = "folder",
                         .folder = pin,
                         .role = SidebarButton::Role::kPinned});
    }
  }
  if (with_trash) {
    buttons.push_back({.label = "Trash",
                       .icon = "trash",
                       .folder = fileoperations::TrashItems(places),
                       .role = SidebarButton::Role::kTrash});
  }
  return buttons;
}

}  // namespace solibre::files
