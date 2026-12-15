// The places of the sidebar and the Trash's folders (files-app R8, R19, R20):
// where each is, which paths show the Trash and the buttons the sidebar is
// made of. Pure.
#ifndef SOLIBRE_FILES_CORE_PLACES_H_
#define SOLIBRE_FILES_CORE_PLACES_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace solibre::files {

/// The places of the sidebar: the home folder, then its six folders.
inline constexpr std::size_t kPlaces = 7;

/// The folders Files shows places of: the home folder, which it never goes
/// above, and the Trash folder, whose `items/` and `records/` are the Trash.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the core and its views read.
struct Places {
  std::string home;
  std::string trash;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The places of a home folder `home`, whose Trash folder is `library/trash`
/// in it, as the filesystem hierarchy says. For the tests and for Text
/// Editor's dialogs, which never show the Trash; Files takes its Trash folder
/// from `<solibre/paths.h>` through `TrashFolder()`.
[[nodiscard]] Places PlacesOf(const std::string &home);

/// Whether `path` is `folder` or below it, whole segments only.
[[nodiscard]] bool AtOrBelow(std::string_view path, std::string_view folder);

/// The display name of a sidebar place (`Home`, `Desktop`, ...), or empty past
/// the last one.
[[nodiscard]] std::string PlaceName(std::size_t place);

/// The folder of a sidebar place, which is the home folder for place 0.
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
    const Places &places, const std::vector<std::string> &pins,
    bool with_trash);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_PLACES_H_
