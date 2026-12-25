#include "display_name.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
// jscpd:ignore-start (Files' `listing.cc` keeps the same two functions, until
// the shared-file-parts adoption makes Files use these)

// The byte ranges are Unicode's table of well-formed UTF-8 (Table 3-7).
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::appframework::detail {

namespace {

// A name over this many bytes is cut to fit a title, within kCutBytes and then
// the three bytes of `…`.
constexpr std::size_t kMostNameBytes = 128;
constexpr std::size_t kCutBytes = 125;
constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
constexpr std::string_view kReplacement = "\xEF\xBF\xBD";

std::uint8_t ByteAt(std::string_view text, std::size_t at) {
  return static_cast<std::uint8_t>(text[at]);
}

// Whether the byte at `at` is a continuation byte in [low, high].
bool Continues(std::string_view text, std::size_t at, std::uint8_t low = 0x80,
               std::uint8_t high = 0xBF) {
  return at < text.size() && ByteAt(text, at) >= low &&
         ByteAt(text, at) <= high;
}

// The length of the three-byte character at `at` that `first` begins, or 0.
std::size_t ThreeByteLength(std::string_view text, std::size_t at,
                            std::uint8_t first) {
  const std::uint8_t low = first == 0xE0 ? 0xA0 : 0x80;
  const std::uint8_t high = first == 0xED ? 0x9F : 0xBF;
  return Continues(text, at + 1, low, high) && Continues(text, at + 2) ? 3 : 0;
}

// The length of the four-byte character at `at` that `first` begins, or 0.
std::size_t FourByteLength(std::string_view text, std::size_t at,
                           std::uint8_t first) {
  const std::uint8_t low = first == 0xF0 ? 0x90 : 0x80;
  const std::uint8_t high = first == 0xF4 ? 0x8F : 0xBF;
  return Continues(text, at + 1, low, high) && Continues(text, at + 2) &&
                 Continues(text, at + 3)
             ? 4
             : 0;
}

// The length of the well-formed UTF-8 character at `at`, or 0 when there is
// none. A NUL is a character here: a name's bytes are shown as they are.
std::size_t ValidLength(std::string_view text, std::size_t at) {
  const std::uint8_t first = ByteAt(text, at);
  if (first < 0x80) {
    return 1;
  }
  if (first >= 0xC2 && first <= 0xDF) {
    return Continues(text, at + 1) ? 2 : 0;
  }
  if (first >= 0xE0 && first <= 0xEF) {
    return ThreeByteLength(text, at, first);
  }
  if (first >= 0xF0 && first <= 0xF4) {
    return FourByteLength(text, at, first);
  }
  return 0;
}

bool IsContinuation(char byte) {
  return (static_cast<std::uint8_t>(byte) & 0xC0) == 0x80;
}

}  // namespace

std::string Printable(std::string_view name) {
  std::string printable;
  printable.reserve(name.size());
  std::size_t at = 0;
  while (at < name.size()) {
    const std::size_t length = ValidLength(name, at);
    if (length == 0) {
      printable += kReplacement;
      ++at;
    } else {
      printable.append(name.substr(at, length));
      at += length;
    }
  }
  return printable;
}

std::string Shortened(std::string_view text, std::size_t most,
                      std::size_t cut) {
  if (text.size() <= most) {
    return std::string(text);
  }
  // Back to the start of the character that the byte after the cut is in.
  while (IsContinuation(text[cut])) {
    --cut;
  }
  std::string shown(text.substr(0, cut));
  shown += kEllipsis;
  return shown;
}

std::string DisplayName(std::string_view name) {
  return Shortened(Printable(name), kMostNameBytes, kCutBytes);
}

}  // namespace solibre::appframework::detail
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// jscpd:ignore-end
