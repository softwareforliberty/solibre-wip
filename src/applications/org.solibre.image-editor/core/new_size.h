// The New Image window's fields (image-editor New Image window): whether a
// field's text is a side, and which. Pure.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_NEW_SIZE_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_NEW_SIZE_H_

#include <optional>
#include <string_view>

namespace solibre::imageeditor {

/// The side `text` gives: a whole number of digits alone, no leading zero,
/// 1 to the size limit; none for anything else.
[[nodiscard]] std::optional<int> ParseSide(std::string_view text);

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_NEW_SIZE_H_
