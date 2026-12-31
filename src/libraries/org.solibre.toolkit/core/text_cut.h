// The one cut of a text at a byte limit on a character boundary
// (grid-editor-follow-ups R6, R24), shared by the grid's pending edit, its
// open edit and the public `CutAtCharacter`. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TEXT_CUT_H_
#define SOLIBRE_TOOLKIT_CORE_TEXT_CUT_H_

#include <cstddef>
#include <string_view>

namespace solibre::toolkit::detail {

/// The longest start of `text` of at most `limit` bytes that ends on a UTF-8
/// character boundary: all of it when it is no longer than `limit`, and an
/// empty one for a `limit` of 0. From `limit` it backs up only over
/// continuation bytes (`10xxxxxx`), stopping at the first other byte or at
/// the start; it validates nothing.
[[nodiscard]] std::string_view CutAt(std::string_view text, std::size_t limit);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TEXT_CUT_H_
