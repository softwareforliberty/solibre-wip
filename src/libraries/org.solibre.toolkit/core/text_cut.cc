#include "text_cut.h"

#include <cstddef>
#include <string_view>

namespace solibre::toolkit::detail {

namespace {

/// A UTF-8 continuation byte is `10xxxxxx`.
constexpr unsigned kContinuationMask = 0xC0U;
constexpr unsigned kContinuationBits = 0x80U;

bool IsContinuation(char byte) {
  return (static_cast<unsigned char>(byte) & kContinuationMask) ==
         kContinuationBits;
}

}  // namespace

std::string_view CutAt(std::string_view text, std::size_t limit) {
  if (text.size() <= limit) {
    return text;
  }
  std::size_t end = limit;
  // Back up to the start of the character that the cut would split.
  while (end > 0 && IsContinuation(text[end])) {
    --end;
  }
  return text.substr(0, end);
}

}  // namespace solibre::toolkit::detail
