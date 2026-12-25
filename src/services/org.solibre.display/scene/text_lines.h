// The mandatory line breaks of a text area's text (toolkit-polish R44): LF,
// CR LF, CR, VT, FF, NEL, LS and PS, a CR LF one break. The one rule the
// rope's sums and the worker's text layout both use. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_TEXT_LINES_H_
#define SOLIBRE_DISPLAY_SCENE_TEXT_LINES_H_

#include <cstddef>
#include <string_view>

namespace solibre::display::scene {

/// How many bytes of the end of `text` are one line break: 2 for a CR LF or
/// a NEL, 3 for an LS or a PS, 1 for any other break, and 0 when `text` does
/// not end in one.
[[nodiscard]] std::size_t TerminatorLength(std::string_view text);

/// How many bytes of the start of `text` are one line break, as above.
[[nodiscard]] std::size_t BreakLengthAt(std::string_view text);

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_TEXT_LINES_H_
