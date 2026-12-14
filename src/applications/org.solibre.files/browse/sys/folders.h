// The system's folders for Files (desktop R54, R56; files-app R23, R27, R33):
// the entries of a folder read with no symlink followed, the count of a
// folder's entries, the clock, and the home and Trash folders' paths.
#ifndef SOLIBRE_FILES_SYS_FOLDERS_H_
#define SOLIBRE_FILES_SYS_FOLDERS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "core/files_ports.h"

namespace solibre::files {

class SysFolders final : public FolderSource {
 public:
  /// Reads the folder at `path`, which is not a symlink: each entry's name,
  /// its kind, size, modified time and permission bits from `fstatat` without
  /// following a link. It stops after `kMostEntries + 1` entries, counted
  /// before any filter, in the file system's order. The errno of a folder that
  /// can't be opened or listed.
  [[nodiscard]] std::expected<std::vector<Entry>, int> Read(
      const std::string &path) override;

  /// Counts the entries of the folder at `path` from its listing alone, with
  /// no `fstatat`, up to `limit + 1`; the errno of a folder that can't be
  /// opened (a symlink is not followed) or listed.
  [[nodiscard]] std::expected<std::size_t, int> Count(
      const std::string &path, bool dot_names, std::size_t limit) override;
};

/// The system's clocks: the monotonic clock in milliseconds and the time of
/// day in seconds.
class SysClock final : public Clock {
 public:
  [[nodiscard]] std::uint64_t Steady() const override;
  [[nodiscard]] std::int64_t Utc() const override;
};

/// The built-in user's home folder, `/users/<name>`.
[[nodiscard]] std::string HomeFolder();

/// The built-in user's Trash folder, `/users/<name>/library/trash`.
[[nodiscard]] std::string TrashFolder();

/// Files' own bundle folder, `/system/current/applications/files.app`, whose
/// icons other apps' windows show.
[[nodiscard]] std::string FilesBundleFolder();

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_FOLDERS_H_
