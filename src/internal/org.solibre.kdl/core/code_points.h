// The spans of code points that the KDL lexer and writer both read. Pure; no
// system call.
#ifndef SOLIBRE_KDL_CORE_CODE_POINTS_H_
#define SOLIBRE_KDL_CORE_CODE_POINTS_H_

#include <algorithm>
#include <array>
#include <cstddef>

namespace solibre::kdl {

/// A span of code points, ends included.
struct CodePoints {
  char32_t first;
  char32_t last;
};

/// Whether `c` is in one of the spans.
template <std::size_t N>
constexpr bool InRanges(char32_t c, const std::array<CodePoints, N> &ranges) {
  return std::ranges::any_of(ranges, [c](const CodePoints &range) {
    return c >= range.first && c <= range.last;
  });
}

/// The code points above the C0 controls that KDL disallows in the text of a
/// document: DEL, the left-to-right and right-to-left marks, the embeddings
/// and overrides, the isolates, and the byte order mark, which the lexer
/// allows only first in a document.
inline constexpr std::array<CodePoints, 5> kDisallowedAboveControls = {
    {{.first = 0x7f, .last = 0x7f},
     {.first = 0x200e, .last = 0x200f},
     {.first = 0x202a, .last = 0x202e},
     {.first = 0x2066, .last = 0x2069},
     {.first = 0xfeff, .last = 0xfeff}}};

}  // namespace solibre::kdl

#endif  // SOLIBRE_KDL_CORE_CODE_POINTS_H_
