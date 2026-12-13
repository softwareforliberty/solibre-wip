// The folders R35's path rules name, as plain folder facts with no sandbox: the
// `O_PATH` descriptors the rules are made from, kept open for the helper's
// life, and the test of whether a device's folder was made after the start.
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SANDBOX_FOLDERS_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SANDBOX_FOLDERS_H_

#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "kit/unique_fd.h"

namespace solibre::display {

/// An `O_PATH` descriptor of the folder `relative` names beneath `base_fd`,
/// which is not a link; or the errno.
[[nodiscard]] std::expected<kit::UniqueFd, int> OpenFolderAt(
    int base_fd, std::string_view relative);

/// The descriptors of `dri/`, `input/` and `seat/`, and the paths of the two
/// device folders. A device folder missing at the start has no descriptor.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the helper's `main.cc` and the sandbox read.
struct SandboxFolders {
  kit::UniqueFd dri;
  kit::UniqueFd input;
  kit::UniqueFd seat;
  std::string dri_path;
  std::string input_path;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Opens `dri/` and `input/` beneath `devices_folder` (an absolute path), read
/// through `root_fd`, and `seat/` beneath `machine_fd`, each as an `O_PATH`
/// descriptor. A missing `dri/` or `input/` is left out; any other failure,
/// and a missing `seat/`, gives its errno.
[[nodiscard]] std::expected<SandboxFolders, int> OpenSandboxFolders(
    int root_fd, int machine_fd, std::string_view devices_folder);

/// The full path of the `dri/` or `input/` that `node` (a device's path) is
/// beneath, when that folder had no descriptor at the start or its kept
/// descriptor shows it removed since (`st_nlink` 0): a rule couldn't name the
/// folder that is there now (R35). Nothing for any other node.
[[nodiscard]] std::optional<std::string> FolderMadeLater(
    const SandboxFolders &folders, std::string_view node);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SANDBOX_FOLDERS_H_
