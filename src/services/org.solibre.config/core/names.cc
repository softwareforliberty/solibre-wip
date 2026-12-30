#include "names.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace solibre::config {

namespace {

constexpr std::size_t kMaxAppIdBytes = 224;
constexpr std::size_t kMaxNameBytes = 64;
constexpr std::size_t kMaxPathNames = 8;

constexpr bool IsLower(char c) { return c >= 'a' && c <= 'z'; }
constexpr bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// `[a-z0-9]+(-[a-z0-9]+)*`, or with a letter first when `starts_with_letter`.
bool IsDashedRun(std::string_view text, bool starts_with_letter) {
  if (text.empty()) {
    return false;
  }
  if (starts_with_letter && !IsLower(text.front())) {
    return false;
  }
  bool after_dash = true;
  for (const char c : text) {
    if (c == '-') {
      if (after_dash) {
        return false;
      }
      after_dash = true;
    } else if (IsLower(c) || IsDigit(c)) {
      after_dash = false;
    } else {
      return false;
    }
  }
  return !after_dash;
}

// Whether `text` is `least` to `most` pieces between `separator`s, each one
// that `accept` takes.
template <typename Accept>
bool AllPieces(std::string_view text, char separator, Accept accept,
               std::size_t most, std::size_t least) {
  std::size_t count = 0;
  while (true) {
    const std::size_t at = text.find(separator);
    const std::string_view piece = text.substr(0, at);
    ++count;
    if (count > most || !accept(piece)) {
      return false;
    }
    if (at == std::string_view::npos) {
      return count >= least;
    }
    text.remove_prefix(at + 1);
  }
}

}  // namespace

bool IsAppId(std::string_view text) {
  return text.size() <= kMaxAppIdBytes &&
         AllPieces(
             text, '.',
             [](std::string_view label) { return IsDashedRun(label, false); },
             kMaxAppIdBytes, 2);
}

bool IsConfigName(std::string_view text) {
  return text.size() <= kMaxNameBytes && IsDashedRun(text, false);
}

bool IsKeyName(std::string_view text) {
  return text.size() <= kMaxNameBytes && IsDashedRun(text, true);
}

bool IsKeyPath(std::string_view text) {
  return AllPieces(text, '/', IsKeyName, kMaxPathNames, 1);
}

namespace {

// What UTF-8 makes of a sequence's bytes.
constexpr unsigned char kAsciiLimit = 0x80;
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;
constexpr unsigned kPayloadBits = 6;
constexpr unsigned kPayloadMask = 0x3F;
constexpr unsigned kLeadBits = 7;
constexpr std::uint32_t kSurrogatesFirst = 0xD800;
constexpr std::uint32_t kSurrogatesLast = 0xDFFF;
constexpr std::uint32_t kLastCodePoint = 0x10FFFF;

// The lead bytes of the sequences of two, three and four bytes, ends included,
// and the least code point each may hold (a lower one is an overlong form).
struct Sequence {
  unsigned char first;
  unsigned char last;
  std::uint32_t least;
};
constexpr std::array<Sequence, 3> kSequences = {
    {{.first = 0xC2, .last = 0xDF, .least = 0x80},
     {.first = 0xE0, .last = 0xEF, .least = 0x800},
     {.first = 0xF0, .last = 0xF4, .least = 0x10000}}};

// The bytes of a UTF-8 sequence from its lead byte, or 0 for a byte that leads
// none.
std::size_t SequenceLength(unsigned char lead) {
  if (lead < kAsciiLimit) {
    return 1;
  }
  for (std::size_t i = 0; i < kSequences.size(); ++i) {
    if (lead >= kSequences.at(i).first && lead <= kSequences.at(i).last) {
      return i + 2;
    }
  }
  return 0;
}

// The code point of a sequence of two to four bytes, or nothing for a byte
// that does not continue it.
std::optional<std::uint32_t> DecodeSequence(std::string_view text,
                                            std::size_t length) {
  // A lead byte of `length` bytes holds 7 - length bits of the code point.
  std::uint32_t code =
      static_cast<unsigned char>(text[0]) & ((1U << (kLeadBits - length)) - 1U);
  for (const char byte : text.substr(1, length - 1)) {
    const auto next = static_cast<unsigned char>(byte);
    if ((next & kContinuationMask) != kContinuation) {
      return std::nullopt;
    }
    code = (code << kPayloadBits) | (next & kPayloadMask);
  }
  return code;
}

// Whether a decoded code point could have been written with fewer bytes, is a
// surrogate, or is past U+10FFFF.
bool IsIllFormed(std::uint32_t code, std::size_t length) {
  return code < kSequences.at(length - 2).least ||
         (code >= kSurrogatesFirst && code <= kSurrogatesLast) ||
         code > kLastCodePoint;
}

}  // namespace

bool IsUtf8(std::string_view text) {
  while (!text.empty()) {
    const std::size_t length =
        SequenceLength(static_cast<unsigned char>(text[0]));
    if (length == 0 || length > text.size()) {
      return false;
    }
    if (length > 1) {
      const std::optional<std::uint32_t> code = DecodeSequence(text, length);
      if (!code.has_value() || IsIllFormed(*code, length)) {
        return false;
      }
    }
    text.remove_prefix(length);
  }
  return true;
}

}  // namespace solibre::config
