// The recent file (file-tracking R26, Recent file): `document "<path>"` nodes
// of KDL, newest first. Pure.
#ifndef SOLIBRE_APP_FRAMEWORK_CORE_RECENT_FILE_H_
#define SOLIBRE_APP_FRAMEWORK_CORE_RECENT_FILE_H_

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace solibre::appframework::detail {

/// The most bytes of the file that are read (R26).
inline constexpr std::size_t kMostRecentFileBytes = std::size_t{64} * 1024;

/// The paths the file's `document` nodes name, in order: a node that isn't
/// one with one string argument, or whose path isn't absolute, is skipped,
/// and at most 10 are kept. Text that isn't KDL, or is over
/// `kMostRecentFileBytes`, gives none.
[[nodiscard]] std::vector<std::string> ParseRecent(std::string_view text);

/// The file's text for `paths`, or none when a path isn't UTF-8.
[[nodiscard]] std::optional<std::string> FormatRecent(
    const std::vector<std::string> &paths);

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_CORE_RECENT_FILE_H_
