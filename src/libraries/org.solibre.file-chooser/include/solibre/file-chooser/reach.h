// How far a window of the file chooser may go: whether it shows the Trash
// (file-libraries R6). Pure.
#ifndef SOLIBRE_FILE_CHOOSER_REACH_H_
#define SOLIBRE_FILE_CHOOSER_REACH_H_

#include <cstdint>
#include <string>

#include <solibre/file-operations/places.h>

namespace solibre::filechooser {

/// Whether the windows of a browser show the Trash (file-libraries R6): Files'
/// do, the Save and Open windows never.
enum class Reach : std::uint8_t { kWithTrash, kWithoutTrash };

/// Whether a window of `reach` may show `path`: every path, with
/// `kWithTrash`; with `kWithoutTrash` none at or below the Trash folder.
[[nodiscard]] bool Reaches(Reach reach, const fileoperations::Places &places,
                           const std::string &path);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_REACH_H_
