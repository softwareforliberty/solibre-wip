// How far a window of the file chooser may go: how high above the home folder
// it reaches, and whether it shows the Trash (file-libraries R6;
// files-whole-filesystem R1, R2). Pure.
#ifndef SOLIBRE_FILE_CHOOSER_REACH_H_
#define SOLIBRE_FILE_CHOOSER_REACH_H_

#include <cstdint>
#include <string>

#include <solibre/file-operations/places.h>

namespace solibre::filechooser {

/// How high above the home folder a window goes: the Save and Open windows
/// keep to the home folder, Files' windows go up to `/`.
enum class Extent : std::uint8_t { kHome, kWhole };

/// What a window of the browser reaches: its extent, and whether it shows the
/// Trash (file-libraries R6): Files' windows do, the Save and Open windows
/// never.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value.
struct Reach {
  /// How high the window goes.
  Extent extent = Extent::kHome;
  /// Whether the window shows the Trash.
  bool with_trash = false;

  /// Whether both reach the same.
  bool operator==(const Reach &other) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Whether a window of `reach` may show `path`: `/` or a plain path, at or
/// below the home folder unless the extent is `kWhole`, and not at or below
/// the Trash folder unless the reach shows the Trash.
[[nodiscard]] bool Reaches(Reach reach, const fileoperations::Places &places,
                           const std::string &path);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_REACH_H_
