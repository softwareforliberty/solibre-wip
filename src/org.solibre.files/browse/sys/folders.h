// The system's folders for Files (desktop R54, R56): the entries of a folder
// read with no symlink followed, and the home folder's path.
#ifndef SOLIBRE_FILES_SYS_FOLDERS_H_
#define SOLIBRE_FILES_SYS_FOLDERS_H_

#include <expected>
#include <string>
#include <vector>

#include "core/files_ports.h"

namespace solibre::files {

class SysFolders final : public FolderSource {
 public:
  /// Reads the folder at `path`, which is not a symlink: each entry's name,
  /// its kind from `fstatat` without following a link, and its size. It stops
  /// after `kMostEntries + 1` entries, counted before any filter, in the file
  /// system's order. The errno of a folder that can't be opened or listed.
  [[nodiscard]] std::expected<std::vector<Entry>, int> Read(
      const std::string &path) override;
};

/// The built-in user's home folder, `/users/<name>`.
[[nodiscard]] std::string HomeFolder();

/// Files' own bundle folder, `/system/current/applications/files.app`, whose
/// icons other apps' windows show.
[[nodiscard]] std::string FilesBundleFolder();

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_FOLDERS_H_
