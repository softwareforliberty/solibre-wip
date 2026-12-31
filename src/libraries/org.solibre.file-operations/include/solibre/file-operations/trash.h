// The Trash's rules (files-app R4, R7, R9, Trash folder): which entries Rename
// and Move to Trash leave alone, and which origins a Trash record may name.
// Pure.
#ifndef SOLIBRE_FILE_OPERATIONS_TRASH_H_
#define SOLIBRE_FILE_OPERATIONS_TRASH_H_

#include <cstddef>
#include <string>

#include <solibre/file-operations/places.h>

namespace solibre::fileoperations {

/// The most bytes a Trash record's origin has.
inline constexpr std::size_t kMostOriginBytes = 1024;

/// Whether the entry at `path` is a protected entry: one of the home folder's
/// six place folders, its `library` folder, or a folder of the Trash folder's
/// path. Rename and Move to Trash are disabled on one.
[[nodiscard]] bool IsProtected(const Places &places, const std::string &path);

/// Whether a Trash record's `origin` is one Put Back may move an entry to: an
/// absolute path of at most 1,024 bytes, anywhere outside the Trash folder,
/// with no empty, `.` or `..` segment (files-whole-filesystem R16).
[[nodiscard]] bool ValidOrigin(const Places &places, const std::string &origin);

/// Whether `path` is an entry directly in the Trash's items folder, which Put
/// Back may take, and not one inside a folder that was trashed (R9).
[[nodiscard]] bool IsTrashEntry(const Places &places, const std::string &path);

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_TRASH_H_
