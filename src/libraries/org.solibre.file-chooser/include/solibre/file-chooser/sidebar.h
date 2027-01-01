// The sidebar's buttons (files-app R8, R19, R20): the display name of each
// place and the buttons the sidebar is made of from the places, the pinned
// folders and the Trash (file-libraries R3). Pure.
#ifndef SOLIBRE_FILE_CHOOSER_SIDEBAR_H_
#define SOLIBRE_FILE_CHOOSER_SIDEBAR_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/file-chooser/reach.h>
#include <solibre/file-operations/places.h>

namespace solibre::filechooser {

/// The display name of a sidebar place (`Home`, `Desktop`, ...), or empty past
/// the last one.
[[nodiscard]] std::string PlaceName(std::size_t place);

/// The name of `/`, the root of the file system (files-whole-filesystem R4):
/// the sidebar's button, the title of its window, the path bar's first button.
inline constexpr std::string_view kComputerName = "Computer";

/// A button of the sidebar.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the view reads.
struct SidebarButton {
  /// What a button is.
  enum class Role : std::uint8_t { kPlace, kPinned, kTrash };

  /// The text the button shows.
  std::string label;
  /// The folder a click shows.
  std::string folder;
  /// What the button is, which gives its icon (R12).
  Role role = Role::kPlace;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The sidebar's buttons for a window of `reach`: at the whole extent
/// `Computer` (`/`) first, then the places, then the pinned folders, then the
/// Trash when the reach shows it. A pin that isn't valid UTF-8 is left out,
/// and at the home extent so is a pin that isn't below the home folder.
[[nodiscard]] std::vector<SidebarButton> SidebarButtons(
    const fileoperations::Places &places, const std::vector<std::string> &pins,
    Reach reach);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_SIDEBAR_H_
