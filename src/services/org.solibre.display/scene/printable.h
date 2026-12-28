// Which text a text control takes: well-formed UTF-8 of code points that are
// printable (display-core R23's rule), and how many code points it holds.
// The worker and the toolkit's text input share it. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_PRINTABLE_H_
#define SOLIBRE_DISPLAY_SCENE_PRINTABLE_H_

#include <cstddef>
#include <string_view>

namespace solibre::display {

/// Whether `text` is printable (display-core R23's rule): well-formed UTF-8
/// with no code point below U+0020 and none from U+007F to U+009F, and not
/// empty.
[[nodiscard]] bool IsPrintable(std::string_view text);

/// How many code points `text` holds (well-formed UTF-8).
[[nodiscard]] std::size_t CodePoints(std::string_view text);

/// Whether `byte` starts a code point of `text`, or is its end.
[[nodiscard]] bool StartsCodePoint(std::string_view text, std::size_t byte);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SCENE_PRINTABLE_H_
