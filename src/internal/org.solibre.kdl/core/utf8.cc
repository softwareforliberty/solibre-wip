#include "utf8.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::kdl {

namespace {

constexpr unsigned char kContinuationMask = 0xc0;
constexpr unsigned char kContinuation = 0x80;
constexpr unsigned char kContinuationValue = 0x3f;
constexpr std::size_t kContinuationBits = 6;
constexpr unsigned char kAscii = 0x80;

// A sequence of one length: the first bytes it can start with, the marker bits
// of its first byte and the mask of the code point's bits that the byte
// carries, and the smallest code point that needs this length (a smaller one
// written this long is overlong).
struct Form {
  unsigned char first_lowest;
  unsigned char first_highest;
  std::size_t length;
  unsigned char marker;
  unsigned char first_value;
  char32_t smallest;
};

// No form starts with 0xc0 or 0xc1 (always overlong) or a byte above 0xf4
// (above the largest code point), nor with a continuation byte.
constexpr std::array<Form, 3> kForms = {{
    {.first_lowest = 0xc2,
     .first_highest = 0xdf,
     .length = 2,
     .marker = 0xc0,
     .first_value = 0x1f,
     .smallest = 0x80},
    {.first_lowest = 0xe0,
     .first_highest = 0xef,
     .length = 3,
     .marker = 0xe0,
     .first_value = 0x0f,
     .smallest = 0x800},
    {.first_lowest = 0xf0,
     .first_highest = 0xf4,
     .length = 4,
     .marker = 0xf0,
     .first_value = 0x07,
     .smallest = 0x10000},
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
    return Decoded{.code_point = first, .length = 1};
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
  return Decoded{.code_point = code_point, .length = form->length};
}

void AppendUtf8(std::string &out, char32_t code_point) {
  if (code_point < kAscii) {
    out += static_cast<char>(code_point);
    return;
  }
  // The shortest form that fits the code point: the last form whose smallest
  // code point is not above it.
  const Form *form = &kForms.front();
  for (const Form &candidate : kForms) {
    if (code_point >= candidate.smallest) {
      form = &candidate;
    }
  }
  const std::size_t shift = kContinuationBits * (form->length - 1);
  out += static_cast<char>(form->marker | (code_point >> shift));
  for (std::size_t i = 1; i < form->length; ++i) {
    const std::size_t part_shift = kContinuationBits * (form->length - 1 - i);
    out += static_cast<char>(kContinuation |
                             ((code_point >> part_shift) & kContinuationValue));
  }
}

}  // namespace solibre::kdl
