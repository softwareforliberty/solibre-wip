// The names that make an app's state folder (file-tracking R27): the edition
// id and the app id, which must be safe to put in a path. Pure.
#ifndef SOLIBRE_APP_FRAMEWORK_CORE_STATE_NAMES_H_
#define SOLIBRE_APP_FRAMEWORK_CORE_STATE_NAMES_H_

#include <cstddef>
#include <string_view>

namespace solibre::appframework::detail {

/// The most characters of an edition id (R27).
inline constexpr std::size_t kMostEditionIdBytes = 64;

/// Whether `edition` is 1 to 64 of `a` to `z`, `0` to `9` and `-`.
[[nodiscard]] bool IsEditionId(std::string_view edition);

/// Whether `id` can name a folder of the state folder: not empty, and
/// holding no `/` and not starting with `.`.
[[nodiscard]] bool IsAppId(std::string_view id);

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_CORE_STATE_NAMES_H_
