#include "text_field.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
  constexpr char32_t kSurrogateFirst = 0xD800;
  constexpr char32_t kSurrogateLast = 0xDFFF;
  constexpr char32_t kLast = 0x10FFFF;
  constexpr std::array<unsigned, 5> kLeadBits = {0, 0x7F, 0x1F, 0x0F, 0x07};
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

// The code points of well-formed UTF-8, as the byte length of each, or
// nothing for text that is not, or that holds a control character.
std::optional<std::vector<std::string_view>> Split(std::string_view text) {
  std::vector<std::string_view> points;
  while (!text.empty()) {
    const std::size_t length =
        SequenceLength(static_cast<unsigned char>(text.front()));
    if (length == 0 || length > text.size()) {
      return std::nullopt;
    }
    const auto value = Decode(text, length);
    if (!value || *value < kFirstPrintable ||
        (*value >= kDelete && *value <= kLastControl)) {
      return std::nullopt;
    }
    points.push_back(text.substr(0, length));
    text.remove_prefix(length);
  }
  return points;
}
// jscpd:ignore-end

}  // namespace

bool TextField::Append(std::string_view text) {
  const auto points = Split(text);
  if (!points) {
    return false;
  }
  bool changed = false;
  for (const std::string_view point : *points) {
    if (code_points_ == kMaxCodePoints) {
      break;
    }
    text_ += point;
    ++code_points_;
    changed = true;
  }
  return changed;
}

bool TextField::Backspace() {
  if (text_.empty()) {
    return false;
  }
  std::size_t last = text_.size() - 1;
  while (last > 0 && (static_cast<unsigned char>(text_[last]) &
                      kContinuationMask) == kContinuation) {
    --last;
  }
  text_.erase(last);
  --code_points_;
  return true;
}

}  // namespace solibre::display
