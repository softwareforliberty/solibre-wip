// The helper makes the runtime folder (R2): every folder of the table with its
// owner and mode, and the socket's path cleared. Every call is relative to a
// descriptor and none follows a link, so a link put in the way is refused.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_RUNTIME_FOLDER_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_RUNTIME_FOLDER_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "shared/runtime_layout.h"

namespace solibre::display {

/// Why the runtime folder could not be made.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value with one helper to print it.
struct RuntimeFolderError {
  enum class Kind {
    kNotAFolder,    // A link or a non-folder where a folder belongs.
    kIsAFolder,     // A folder where the socket belongs.
    kCannotCreate,  // Any other failure, with its errno.
  };

  Kind kind = Kind::kCannotCreate;
  std::string path;
  int error = 0;

  /// The helper's message for it (R2).
  [[nodiscard]] std::string Message() const;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Makes the folders of `layout`, a parent before its children, beneath
/// `root_fd` (the machine runtime folder): creates each missing folder and sets
/// the owner and mode of each, then removes whatever is at the socket's path
/// unless it is a folder. Entries that are neither folders nor the socket are
/// the core's and are left alone. `root_path` names the root in messages.
[[nodiscard]] std::optional<RuntimeFolderError> MakeRuntimeFolder(
    int root_fd, std::string_view root_path,
    const std::vector<LayoutEntry> &layout);

/// The seat helper's rows of the runtime folder, until it is removed: the
/// device helper's (`RuntimeLayout`) with `seat/` less its set-group-id bit,
/// the socket at its old path, and the workers' folder emptied.
[[nodiscard]] std::vector<LayoutEntry> SeatHelperLayout(const LayoutIds &ids);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_RUNTIME_FOLDER_H_
