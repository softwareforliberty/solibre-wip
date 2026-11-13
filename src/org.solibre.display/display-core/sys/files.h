// Small files: reading a settings file, and replacing the frame times (R20,
// R31).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_FILES_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_FILES_H_

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "shared/unique_fd.h"

namespace solibre::display {

/// The file's text, nothing when it doesn't exist, or the errno. A file of
/// more than `limit` bytes is `EFBIG`.
std::expected<std::optional<std::string>, int> ReadSmallFile(
    const std::string &path, std::size_t limit);

/// A descriptor of the folder at `path`, for `ReplaceFile`, or the errno
/// (`ENOTDIR` for a file, `ENOENT` for a path that isn't there).
std::expected<UniqueFd, int> OpenFolder(const std::string &path);

/// Writes `<name>.new` in the folder `directory` and renames it over `name`,
/// so a reader sees the old text or the new, never a part. The errno on a
/// failure, after which `<name>.new` is gone. A `name` with a slash is
/// `EINVAL`.
std::expected<void, int> ReplaceFile(int directory, std::string_view name,
                                     std::string_view text);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_FILES_H_
