#include "printable.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace solibre::display {
namespace {

// jscpd:ignore-start (display-core and the worker are programs that share only
// the protocol, so each holds its own UTF-8 decoder)
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;
constexpr char32_t kFirstPrintable = 0x20;
constexpr char32_t kDelete = 0x7F;
constexpr char32_t kLastControl = 0x9F;

// The byte length of the sequence a lead byte starts, or 0 for a byte that
// cannot start one.
std::size_t SequenceLength(unsigned char lead) {
  constexpr unsigned char kTwoMask = 0xE0;
  constexpr unsigned char kTwo = 0xC0;
  constexpr unsigned char kThreeMask = 0xF0;
  constexpr unsigned char kThree = 0xE0;
  constexpr unsigned char kFourMask = 0xF8;
  constexpr unsigned char kFour = 0xF0;
  if (lead < kContinuation) {
    return 1;
  }
  if ((lead & kTwoMask) == kTwo) {
    return 2;
  }
  if ((lead & kThreeMask) == kThree) {
    return 3;
  }
  if ((lead & kFourMask) == kFour) {
    return 4;
  }
  return 0;
}

// The value of the `length` bytes at the start of `text`, or nothing when a
// continuation byte is wrong, the form is overlong, or the value is a
// surrogate or above U+10FFFF.
std::optional<char32_t> Decode(std::string_view text, std::size_t length) {
  constexpr std::array<char32_t, 5> kMinimum = {0, 0, 0x80, 0x800, 0x10000};
  constexpr std::array<unsigned, 5> kLeadBits = {0, 0x7F, 0x1F, 0x0F, 0x07};
  constexpr char32_t kSurrogateFirst = 0xD800;
  constexpr char32_t kSurrogateLast = 0xDFFF;
  constexpr char32_t kLast = 0x10FFFF;
  constexpr unsigned kPayloadBits = 6;
  char32_t value =
      static_cast<unsigned char>(text.front()) & kLeadBits.at(length);
  for (std::size_t i = 1; i < length; ++i) {
    const auto byte = static_cast<unsigned char>(text[i]);
    if ((byte & kContinuationMask) != kContinuation) {
      return std::nullopt;
    }
    value = (value << kPayloadBits) | (byte & ~kContinuationMask);
  }
  if (value < kMinimum.at(length) || value > kLast ||
      (value >= kSurrogateFirst && value <= kSurrogateLast)) {
    return std::nullopt;
  }
  return value;
}

// The number of code points of well-formed UTF-8, counting each only when
// `all_printable` is false or it is printable; nothing when the text is not
// well formed, or when one is not printable and `all_printable` says all must
// be.
std::optional<std::size_t> Count(std::string_view text, bool all_printable) {
  std::size_t count = 0;
  while (!text.empty()) {
    const std::size_t length =
        SequenceLength(static_cast<unsigned char>(text.front()));
    if (length == 0 || length > text.size()) {
      return std::nullopt;
    }
    const std::optional<char32_t> value = Decode(text, length);
    if (!value) {
      return std::nullopt;
    }
    if (all_printable && (*value < kFirstPrintable ||
                          (*value >= kDelete && *value <= kLastControl))) {
      return std::nullopt;
    }
    ++count;
    text.remove_prefix(length);
  }
  return count;
}
// jscpd:ignore-end

}  // namespace

bool IsPrintable(std::string_view text) {
  return !text.empty() && Count(text, true).has_value();
}

std::size_t CodePoints(std::string_view text) {
  return Count(text, false).value_or(0);
}

bool StartsCodePoint(std::string_view text, std::size_t byte) {
  return byte >= text.size() || (static_cast<unsigned char>(text[byte]) &
                                 kContinuationMask) != kContinuation;
}

}  // namespace solibre::display
