// Paths put together from their parts, so no code writes a slash in a string.
#ifndef SOLIBRE_DISPLAY_HELPER_COMMON_SYS_PATH_JOIN_H_
#define SOLIBRE_DISPLAY_HELPER_COMMON_SYS_PATH_JOIN_H_

#include <initializer_list>
#include <string>
#include <string_view>

namespace solibre::display {

/// The parts with one slash between each two. An empty part is left out, and a
/// slash that ends a part or starts the next is not doubled. A first part that
/// starts with a slash keeps it.
[[nodiscard]] std::string JoinPath(
    std::initializer_list<std::string_view> parts);

/// The path with its leading slashes taken off, to read beneath a root folder.
[[nodiscard]] std::string_view RelativeToRoot(std::string_view path);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_HELPER_COMMON_SYS_PATH_JOIN_H_
