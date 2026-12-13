// Turns a caller's syspath into a path beneath the sysfs root (R18), and the
// helpers for the paths it works on.
#ifndef SOLIBRE_UDEV_CORE_SYSPATH_H_
#define SOLIBRE_UDEV_CORE_SYSPATH_H_

#include <expected>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "ports.h"

namespace solibre::udev {

/// Resolves `path`, which must lie under `root` or under the `/sys/` alias of
/// it. The alias is mapped to the root, never opened. `.`, `..` and up to 40
/// symlinks, read through `links`, are followed. Gives the resolved path
/// relative to the root, with no leading slash and empty for the root itself.
/// Fails with `EINVAL` when the path or a link leads outside the root, the
/// path is not under the root or the alias, more than 40 links are followed
/// (a loop included), or a link cannot be read. An entry that is missing is
/// not an error: the caller finds that the device is not there.
[[nodiscard]] std::expected<std::string, int> ResolveSyspath(
    std::string_view path, std::string_view root, const LinkReader &links);

/// Splits `path` at its slashes into the non-empty components. The views
/// point into `path`, which must outlive them.
[[nodiscard]] std::vector<std::string_view> SplitPath(std::string_view path);

/// Joins the non-empty `parts` with a slash between each two.
[[nodiscard]] std::string JoinPath(
    std::initializer_list<std::string_view> parts);

/// Gives the last non-empty component of `path`, or an empty view for a path
/// with none. The view points into `path`.
[[nodiscard]] std::string_view LastComponent(std::string_view path);

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_CORE_SYSPATH_H_
