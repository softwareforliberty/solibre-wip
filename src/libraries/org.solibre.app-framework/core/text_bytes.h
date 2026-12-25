// Whether a file's bytes are a text (spreadsheet R26): the scene's check of
// text, over the bytes a file gave. Pure.
#ifndef SOLIBRE_APP_FRAMEWORK_CORE_TEXT_BYTES_H_
#define SOLIBRE_APP_FRAMEWORK_CORE_TEXT_BYTES_H_

#include <span>

namespace solibre::appframework::detail {

/// Whether `bytes` are valid UTF-8 holding no NUL, as the scene says of a
/// text.
[[nodiscard]] bool BytesAreText(std::span<const char> bytes);

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_CORE_TEXT_BYTES_H_
