// Whether a text may be shown as a title, a segment or an item (toolkit-parts
// R19, R24, R70): the scene's check of display text, for the layers above
// `core/`, which do not include the scene. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_DISPLAY_TEXT_H_
#define SOLIBRE_TOOLKIT_CORE_DISPLAY_TEXT_H_

#include <cstddef>
#include <string_view>

namespace solibre::toolkit::detail {

/// Whether `text` is valid UTF-8 with no control character and no
/// bidirectional override, as the scene says of a title.
[[nodiscard]] bool IsDisplayText(std::string_view text);

/// The most bytes of a title, where nothing says fewer.
inline constexpr std::size_t kLongestTitle = 255;

/// Whether `text` is a title: 1 to `most_bytes` bytes of display text.
[[nodiscard]] bool IsTitle(std::string_view text,
                           std::size_t most_bytes = kLongestTitle);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_DISPLAY_TEXT_H_
