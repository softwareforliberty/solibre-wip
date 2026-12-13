// The device helper makes the runtime folder (R2) holding only `CAP_CHOWN`:
// every folder of the table with its owner, group and mode, each reached from
// its parent's descriptor, none through a link.
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_RUNTIME_FOLDER_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_RUNTIME_FOLDER_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "shared/runtime_layout.h"

namespace solibre::display {

/// Why the runtime folder could not be made.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct RuntimeFolderError {
  enum class Kind {
    kNotAFolder,    // A link or a non-folder where a folder belongs.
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
/// `machine_fd` (the machine runtime folder): `mkdirat` when missing; nothing
/// when the owner, group and mode (set-group-id bit included) already match;
/// otherwise `fchownat` to root, `fchmodat` to the table's mode, then
/// `fchownat` to the table's owner and group. Sockets and files are made by
/// others and skipped. `machine_path` names the folder in messages.
[[nodiscard]] std::optional<RuntimeFolderError> MakeRuntimeFolder(
    int machine_fd, std::string_view machine_path,
    const std::vector<LayoutEntry> &layout);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_RUNTIME_FOLDER_H_
