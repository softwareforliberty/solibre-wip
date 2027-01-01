#include <solibre/file-chooser/reach.h>
#include <solibre/file-chooser/sidebar.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>

namespace solibre::filechooser {

namespace {

// Each place's display name.
constexpr std::array<std::string_view, fileoperations::kPlaces> kNames{
    "Home", "Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"};

}  // namespace

std::string PlaceName(std::size_t place) {
  return place < kNames.size() ? std::string(kNames.at(place)) : std::string();
}

std::vector<SidebarButton> SidebarButtons(const fileoperations::Places &places,
                                          const std::vector<std::string> &pins,
                                          Reach reach) {
  std::vector<SidebarButton> buttons;
  buttons.reserve(fileoperations::kPlaces);
  const bool whole = reach.extent == Extent::kWhole;
  if (whole) {
    buttons.push_back({.label = std::string(kComputerName),
                       .folder = std::string(1, '/'),
                       .role = SidebarButton::Role::kPlace});
  }
  for (std::size_t place = 0; place < fileoperations::kPlaces; ++place) {
    buttons.push_back({.label = PlaceName(place),
                       .folder = fileoperations::PlacePath(places, place),
                       .role = SidebarButton::Role::kPlace});
  }
  for (const std::string &pin : pins) {
    const bool reached = whole || fileoperations::Below(pin, places.home);
    if (reached && fileoperations::Printable(pin) == pin) {
      buttons.push_back(
          {.label = fileoperations::DisplayName(fileoperations::BaseName(pin)),
           .folder = pin,
           .role = SidebarButton::Role::kPinned});
    }
  }
  if (reach.with_trash) {
    buttons.push_back({.label = "Trash",
                       .folder = fileoperations::TrashItems(places),
                       .role = SidebarButton::Role::kTrash});
  }
  return buttons;
}

}  // namespace solibre::filechooser
