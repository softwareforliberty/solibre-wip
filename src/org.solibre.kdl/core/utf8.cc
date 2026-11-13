#include "utf8.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace solibre::kdl {

namespace {

constexpr unsigned char kContinuationMask = 0xc0;
constexpr unsigned char kContinuation = 0x80;
constexpr unsigned char kContinuationValue = 0x3f;
constexpr unsigned kContinuationBits = 6;
constexpr unsigned char kAscii = 0x80;

// A sequence of one length: the first bytes it can start with, the bits of
// the code point that the first byte carries, and the smallest code point that
// needs this length (a smaller one written this long is overlong).
struct Form {
  unsigned char first_lowest;
  unsigned char first_highest;
  std::size_t length;
  unsigned char first_value;
  char32_t smallest;
};

// No form starts with 0xc0 or 0xc1 (always overlong) or a byte above 0xf4
// (above the largest code point), nor with a continuation byte.
constexpr std::array<Form, 3> kForms = {{
    {0xc2, 0xdf, 2, 0x1f, 0x80},
    {0xe0, 0xef, 3, 0x0f, 0x800},
    {0xf0, 0xf4, 4, 0x07, 0x10000},
}};

constexpr char32_t kLargest = 0x10ffff;
constexpr char32_t kSurrogateFirst = 0xd800;
constexpr char32_t kSurrogateLast = 0xdfff;

const Form *FormStartingWith(unsigned char byte) {
  for (const Form &form : kForms) {
    if (byte >= form.first_lowest && byte <= form.first_highest) {
      return &form;
    }
  }
  return nullptr;
}

bool IsAllowed(char32_t code_point, const Form &form) {
  return code_point >= form.smallest && code_point <= kLargest &&
         (code_point < kSurrogateFirst || code_point > kSurrogateLast);
}

}  // namespace

std::optional<Decoded> DecodeAt(std::string_view text, std::size_t offset) {
  if (offset >= text.size()) {
    return std::nullopt;
  }
  const auto first = static_cast<unsigned char>(text[offset]);
  if (first < kAscii) {
    return Decoded{first, 1};
  }
  const Form *form = FormStartingWith(first);
  if (form == nullptr || text.size() - offset < form->length) {
    return std::nullopt;
  }
  char32_t code_point = first & form->first_value;
  for (std::size_t i = 1; i < form->length; ++i) {
    const auto byte = static_cast<unsigned char>(text[offset + i]);
    if ((byte & kContinuationMask) != kContinuation) {
      return std::nullopt;
    }
    code_point =
        (code_point << kContinuationBits) | (byte & kContinuationValue);
  }
  if (!IsAllowed(code_point, *form)) {
    return std::nullopt;
  }
  return Decoded{code_point, form->length};
}

}  // namespace solibre::kdl
