#include "document_text.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>

// The byte ranges are Unicode's table of well-formed UTF-8 (Table 3-7).
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::texteditor {

namespace {

constexpr char kLf = '\n';
constexpr char kCr = '\r';

std::uint8_t ByteAt(std::span<const char> bytes, std::size_t at) {
  return static_cast<std::uint8_t>(bytes[at]);
}

// Whether the byte at `at` is a continuation byte in [low, high].
bool Continues(std::span<const char> bytes, std::size_t at,
               std::uint8_t low = 0x80, std::uint8_t high = 0xBF) {
  return at < bytes.size() && ByteAt(bytes, at) >= low &&
         ByteAt(bytes, at) <= high;
}

// The length of the three-byte character at `at` that `first` begins, or 0.
std::size_t ThreeByteLength(std::span<const char> bytes, std::size_t at,
                            std::uint8_t first) {
  const std::uint8_t low = first == 0xE0 ? 0xA0 : 0x80;
  const std::uint8_t high = first == 0xED ? 0x9F : 0xBF;
  return Continues(bytes, at + 1, low, high) && Continues(bytes, at + 2) ? 3
                                                                         : 0;
}

// The length of the four-byte character at `at` that `first` begins, or 0.
std::size_t FourByteLength(std::span<const char> bytes, std::size_t at,
                           std::uint8_t first) {
  const std::uint8_t low = first == 0xF0 ? 0x90 : 0x80;
  const std::uint8_t high = first == 0xF4 ? 0x8F : 0xBF;
  return Continues(bytes, at + 1, low, high) && Continues(bytes, at + 2) &&
                 Continues(bytes, at + 3)
             ? 4
             : 0;
}

// The length of the well-formed UTF-8 character at `at`, or 0 when there is
// none: a byte that begins no character, an overlong or surrogate or too
// large one, a truncated one, or a NUL (which text doesn't hold).
std::size_t CharacterLength(std::span<const char> bytes, std::size_t at) {
  const std::uint8_t first = ByteAt(bytes, at);
  if (first == 0) {
    return 0;
  }
  if (first < 0x80) {
    return 1;
  }
  if (first >= 0xC2 && first <= 0xDF) {
    return Continues(bytes, at + 1) ? 2 : 0;
  }
  if (first >= 0xE0 && first <= 0xEF) {
    return ThreeByteLength(bytes, at, first);
  }
  if (first >= 0xF0 && first <= 0xF4) {
    return FourByteLength(bytes, at, first);
  }
  return 0;
}

// The ending a first line break gives: `byte` is its first byte, and `crlf`
// says it is a CR followed by an LF.
Ending EndingOf(char byte, bool crlf) {
  if (byte == kLf) {
    return Ending::kLf;
  }
  return crlf ? Ending::kCrLf : Ending::kCr;
}

bool IsText(std::span<const char> bytes) {
  std::size_t at = 0;
  while (at < bytes.size()) {
    const std::size_t length = CharacterLength(bytes, at);
    if (length == 0) {
      return false;
    }
    at += length;
  }
  return true;
}

}  // namespace

std::expected<Decoded, NotText> Decode(std::span<char> bytes) {
  if (!IsText(bytes)) {
    return std::unexpected(NotText{});
  }
  Decoded decoded;
  bool first_break = true;
  std::size_t written = 0;
  for (std::size_t read = 0; read < bytes.size(); ++read) {
    char byte = bytes[read];
    if (byte == kCr || byte == kLf) {
      const bool crlf =
          byte == kCr && read + 1 < bytes.size() && bytes[read + 1] == kLf;
      if (first_break) {
        first_break = false;
        decoded.ending = EndingOf(byte, crlf);
      }
      read += crlf ? 1 : 0;
      byte = kLf;
    }
    bytes[written++] = byte;
  }
  decoded.size = written;
  return decoded;
}

std::string Encoder::Encode(std::string_view chunk) const {
  if (ending_ == Ending::kLf) {
    return std::string(chunk);
  }
  const std::string_view ending = ending_ == Ending::kCrLf ? "\r\n" : "\r";
  std::string encoded;
  encoded.reserve(chunk.size());
  for (const char byte : chunk) {
    if (byte == kLf) {
      encoded += ending;
    } else {
      encoded += byte;
    }
  }
  return encoded;
}

}  // namespace solibre::texteditor
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
