// UTF-8 decoding for the KDL parser. Pure; no system call.
#ifndef SOLIBRE_KDL_CORE_UTF8_H_
#define SOLIBRE_KDL_CORE_UTF8_H_

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::kdl {

/// One code point and the number of bytes it took.
struct Decoded {
  char32_t code_point = 0;
  std::size_t length = 0;
};

/// Decodes the code point that starts at `offset`. Gives nothing at the end of
/// the text, and for bytes that are not well-formed UTF-8: a stray
/// continuation byte, a truncated or overlong sequence, a surrogate, or a
/// value above U+10FFFF.
std::optional<Decoded> DecodeAt(std::string_view text, std::size_t offset);

/// Appends the UTF-8 bytes of a code point, which must be a Unicode scalar
/// value (not a surrogate, not above U+10FFFF).
void AppendUtf8(std::string &out, char32_t code_point);

}  // namespace solibre::kdl

#endif  // SOLIBRE_KDL_CORE_UTF8_H_
