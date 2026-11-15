#include "sys/sandbox_folders.h"

#include <fcntl.h>
#include <sys/stat.h>

#include <cerrno>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "helper-common/sys/path_join.h"
#include "kit/unique_fd.h"
#include "shared/runtime_layout.h"

namespace solibre::display {

namespace {

constexpr std::string_view kDriName = "dri";
constexpr std::string_view kInputName = "input";

// A device folder: an invalid descriptor when it is missing.
std::expected<kit::UniqueFd, int> OpenDeviceFolder(int root_fd,
                                                   std::string_view path) {
  auto folder = OpenFolderAt(root_fd, RelativeToRoot(path));
  return !folder && folder.error() == ENOENT
             ? std::expected<kit::UniqueFd, int>(kit::UniqueFd())
             : std::move(folder);
}

// The folder's own path when the node is beneath it and it was made after the
// start: it was missing then, or has been removed since.
std::optional<std::string> MadeLater(const kit::UniqueFd &kept,
                                     const std::string &path,
                                     std::string_view node) {
  const bool beneath = !path.empty() && node.size() > path.size() &&
                       node.starts_with(path) && node[path.size()] == '/';
  struct stat info {};
  const bool removed =
      !kept.Valid() || ::fstat(kept.Get(), &info) != 0 || info.st_nlink == 0;
  return beneath && removed ? std::optional<std::string>(path) : std::nullopt;
}

}  // namespace

// An `O_PATH` descriptor of the folder `relative` names beneath `base_fd`.
std::expected<kit::UniqueFd, int> OpenFolderAt(int base_fd,
                                               std::string_view relative) {
  const std::string name(relative);
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd folder(::openat(base_fd, name.c_str(),
                                O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  if (!folder.Valid()) {
    return std::unexpected(errno);
  }
  return folder;
}

std::expected<SandboxFolders, int> OpenSandboxFolders(
    int root_fd, int machine_fd, std::string_view devices_folder) {
  SandboxFolders folders;
  folders.dri_path = JoinPath({devices_folder, kDriName});
  folders.input_path = JoinPath({devices_folder, kInputName});
  auto dri = OpenDeviceFolder(root_fd, folders.dri_path);
  if (!dri) {
    return std::unexpected(dri.error());
  }
  auto input = OpenDeviceFolder(root_fd, folders.input_path);
  if (!input) {
    return std::unexpected(input.error());
  }
  auto seat = OpenFolderAt(machine_fd, kSeatFolder);
  if (!seat) {
    return std::unexpected(seat.error());
  }
  folders.dri = std::move(*dri);
  folders.input = std::move(*input);
  folders.seat = std::move(*seat);
  return folders;
}

std::optional<std::string> FolderMadeLater(const SandboxFolders &folders,
                                           std::string_view node) {
  if (auto dri = MadeLater(folders.dri, folders.dri_path, node)) {
    return dri;
  }
  return MadeLater(folders.input, folders.input_path, node);
}

}  // namespace solibre::display
