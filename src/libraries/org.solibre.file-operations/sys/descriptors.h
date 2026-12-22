// Descriptors for Files' file system edge (files-app Q1): the walk from the
// root down a path that follows no link, over the service kit's owned
// descriptor.
#ifndef SOLIBRE_FILE_OPERATIONS_SYS_DESCRIPTORS_H_
#define SOLIBRE_FILE_OPERATIONS_SYS_DESCRIPTORS_H_

#include <dirent.h>
#include <unistd.h>

#include <cerrno>
#include <expected>
#include <memory>
#include <string>
#include <utility>

#include "kit/unique_fd.h"

namespace solibre::fileoperations {

/// Closes a folder stream, and with it the descriptor it owns.
struct DirCloser {
  void operator()(DIR *stream) const { ::closedir(stream); }
};

/// An owned folder stream.
using UniqueDir = std::unique_ptr<DIR, DirCloser>;

/// The stream of the folder `folder`, which it takes over; the errno of what
/// fails, with `folder` closed.
[[nodiscard]] inline std::expected<UniqueDir, int> StreamOf(
    kit::UniqueFd folder) {
  DIR *const stream = ::fdopendir(folder.Get());
  if (stream == nullptr) {
    return std::unexpected(errno);
  }
  // The stream owns the descriptor from here, and closes it.
  static_cast<void>(folder.Release());
  return UniqueDir(stream);
}

/// An entry as its folder and its name in it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the calls read.
struct Located {
  kit::UniqueFd folder;
  std::string name;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Opens the folder `name` of the folder `parent`, never through a link, for
/// reading when `to_read`, else only to go through it and to act on its
/// entries; the errno of what fails.
[[nodiscard]] std::expected<kit::UniqueFd, int> OpenFolderAt(
    int parent, const std::string &name, bool to_read);

/// Opens the folder at the absolute `path`, one segment at a time and through
/// no link, for reading when `to_read`; the errno of what fails, `ELOOP` or
/// `ENOTDIR` for a link in the way.
[[nodiscard]] std::expected<kit::UniqueFd, int> OpenFolderPath(
    const std::string &path, bool to_read);

/// The entry at the absolute `path` as the folder that holds it, opened through
/// no link, and its name; `EINVAL` for a path with no name, such as `/`.
[[nodiscard]] std::expected<Located, int> Locate(const std::string &path);

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_SYS_DESCRIPTORS_H_
