// Cutting a text at a byte limit without splitting a character
// (grid-editor-follow-ups R24).
#ifndef SOLIBRE_TOOLKIT_TEXT_CUT_H_
#define SOLIBRE_TOOLKIT_TEXT_CUT_H_

#include <cstddef>
#include <string_view>

#include <solibre/toolkit/export.h>

namespace solibre::toolkit {

/// The longest start of `text` of at most `limit` bytes that ends on a UTF-8
/// character boundary: all of `text` when it is no longer than `limit`, and an
/// empty view for a `limit` of 0. From `limit` it backs up only over
/// continuation bytes (`10xxxxxx`), stopping at the first other byte or at the
/// start: it validates nothing. The view is into `text`.
[[nodiscard]] SOLIBRE_TOOLKIT_EXPORT std::string_view CutAtCharacter(
    std::string_view text, std::size_t limit);

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TEXT_CUT_H_
