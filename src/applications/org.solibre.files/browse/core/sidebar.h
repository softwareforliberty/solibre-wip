// The sidebar's buttons (files-app R8, R19, R20): the display name of each
// place and the buttons the sidebar is made of from the places, the pinned
// folders and the Trash. Pure.
#ifndef SOLIBRE_FILES_CORE_SIDEBAR_H_
#define SOLIBRE_FILES_CORE_SIDEBAR_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <solibre/file-operations/places.h>

namespace solibre::files {

/// The display name of a sidebar place (`Home`, `Desktop`, ...), or empty past
/// the last one.
[[nodiscard]] std::string PlaceName(std::size_t place);

/// A button of the sidebar.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the view reads.
struct SidebarButton {
  enum class Role : std::uint8_t { kPlace, kPinned, kTrash };

  std::string label;
  /// The name of its icon: `folder`, or `trash`.
  std::string icon;
  /// The folder a click shows.
  std::string folder;
  Role role = Role::kPlace;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The sidebar's buttons: the places, then the pinned folders, then the Trash
/// when `with_trash`. A pin that isn't valid UTF-8 or isn't below the home
/// folder is left out.
[[nodiscard]] std::vector<SidebarButton> SidebarButtons(
    const fileoperations::Places &places, const std::vector<std::string> &pins,
    bool with_trash);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_SIDEBAR_H_
