// How a file's name is shown in a title or a Save window (text-editor R20,
// R25): as valid UTF-8, and cut when long, as Files shows a name. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_DISPLAY_NAME_H_
#define SOLIBRE_TOOLKIT_CORE_DISPLAY_NAME_H_

#include <string>
#include <string_view>

namespace solibre::toolkit::detail {

/// `name` as valid UTF-8: each byte that isn't part of a valid sequence is
/// U+FFFD.
[[nodiscard]] std::string Printable(std::string_view name);

/// `name` as a title shows it: `Printable`, then, when that is over 128
/// bytes, cut at the last character boundary within 125 bytes and ended with
/// `…`.
[[nodiscard]] std::string DisplayName(std::string_view name);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_DISPLAY_NAME_H_
