#include "values.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// Our own header, which is not the C library's.
#include "limits.h"  // NOLINT(modernize-deprecated-headers)

namespace solibre::display::scene {
namespace {

std::unexpected<std::string> Problem(std::string text) {
  return std::unexpected(std::move(text));
}

// The bytes of a console control: below the space, DEL, and a C1 control,
// which UTF-8 holds as 0xC2 then a byte from 0x80 to 0x9F.
constexpr unsigned char kSpace = 0x20;
constexpr unsigned char kDelete = 0x7F;
constexpr unsigned char kC1Lead = 0xC2;
constexpr unsigned char kC1Mask = 0xE0;
constexpr unsigned char kC1Bits = 0x80;
constexpr unsigned kNibbleBits = 4;
constexpr unsigned kNibbleMask = 0xF;

// Whether the bytes at `at` are a C1 control.
bool IsC1At(std::string_view text, std::size_t at) {
  return static_cast<unsigned char>(text[at]) == kC1Lead &&
         at + 1 < text.size() &&
         (static_cast<unsigned char>(text[at + 1]) & kC1Mask) == kC1Bits;
}

// The app's text as the text of a problem: each byte of a control as `\x` and
// two hex digits, so that a console never takes it for commands or for a line
// of another program.
std::string Printable(std::string_view text) {
  constexpr std::string_view kDigits = "0123456789abcdef";
  std::string out;
  std::size_t kept = 0;
  const auto escape = [&](std::size_t from, std::size_t count) {
    out.append(text.substr(kept, from - kept));
    for (std::size_t at = from; at < from + count; ++at) {
      const auto byte = static_cast<unsigned char>(text[at]);
      out += "\\x";
      out += kDigits[byte >> kNibbleBits];
      out += kDigits[byte & kNibbleMask];
    }
    kept = from + count;
  };
  for (std::size_t at = 0; at < text.size(); ++at) {
    const auto byte = static_cast<unsigned char>(text[at]);
    if (byte < kSpace || byte == kDelete) {
      escape(at, 1);
    } else if (IsC1At(text, at)) {
      escape(at, 2);
      ++at;
    }
  }
  out.append(text.substr(kept));
  return out;
}

// A number as the text of a problem: its text, quoted.
std::string Quoted(std::string_view text) {
  return "'" + Printable(text) + "'";
}

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// How many digits start the text.
std::size_t DigitsAt(std::string_view text, std::size_t from) {
  std::size_t end = from;
  while (end < text.size() && IsDigit(text[end])) {
    ++end;
  }
  return end - from;
}

// Whether the text is the spec's Decimal.
bool IsDecimal(std::string_view text) {
  std::size_t at = !text.empty() && text.front() == '-' ? 1 : 0;
  const std::size_t whole = DigitsAt(text, at);
  if (whole == 0) {
    return false;
  }
  at += whole;
  if (at == text.size()) {
    return true;
  }
  if (text[at] != '.') {
    return false;
  }
  ++at;
  const std::size_t fraction = DigitsAt(text, at);
  return fraction != 0 && at + fraction == text.size();
}

// A decimal inside [low, high], or why not.
std::expected<double, std::string> DecimalIn(std::string_view text, double low,
                                             double high) {
  const auto number = ParseDecimal(text);
  if (!number) {
    return number;
  }
  if (*number < low || *number > high) {
    return Problem(Quoted(text) + " is out of range");
  }
  return number;
}

// Whether the text is a name of the theme: a role or a token.
bool IsName(std::string_view text) {
  if (text.empty() || text.front() < 'a' || text.front() > 'z') {
    return false;
  }
  return std::ranges::all_of(text, [](char c) {
    const bool lower = c >= 'a' && c <= 'z';
    return lower || IsDigit(c) || c == '.' || c == '-';
  });
}

// A name, or a decimal from 0 to the most.
std::expected<Quantity, std::string> ParseQuantity(std::string_view text,
                                                   double most,
                                                   std::string_view what) {
  if (text.size() > kMaxValueBytes) {
    return Problem(std::string(what) + " is longer than 64 bytes");
  }
  if (IsName(text)) {
    return Quantity{.name = std::string(text), .number = 0};
  }
  const auto number = DecimalIn(text, 0, most);
  if (!number) {
    return Problem(std::string(what) + " " + Quoted(text) +
                   " is not a name or a decimal from 0 to " +
                   std::to_string(static_cast<int>(most)));
  }
  return Quantity{.name = {}, .number = *number};
}

constexpr int kHexLetterBase = 10;  // `a` is ten.

// The value of one hexadecimal digit, or nothing.
std::optional<std::uint8_t> HexValue(char c) {
  if (IsDigit(c)) {
    return static_cast<std::uint8_t>(c - '0');
  }
  if (c >= 'a' && c <= 'f') {
    return static_cast<std::uint8_t>(c - 'a' + kHexLetterBase);
  }
  if (c >= 'A' && c <= 'F') {
    return static_cast<std::uint8_t>(c - 'A' + kHexLetterBase);
  }
  return std::nullopt;
}

// The channel two hexadecimal digits at `at` give, or nothing.
std::optional<std::uint8_t> Channel(std::string_view text, std::size_t at) {
  const auto high = HexValue(text[at]);
  const auto low = HexValue(text[at + 1]);
  if (!high || !low) {
    return std::nullopt;
  }
  return static_cast<std::uint8_t>((*high << kNibbleBits) | *low);
}

constexpr std::size_t kRgbDigits = 7;   // `#` and six digits.
constexpr std::size_t kRgbaDigits = 9;  // `#` and eight.
constexpr std::uint8_t kOpaque = 255;

// `#rrggbb` or `#rrggbbaa`, or nothing.
std::optional<Rgba> HexColour(std::string_view text) {
  if (text.empty() || text.front() != '#' ||
      (text.size() != kRgbDigits && text.size() != kRgbaDigits)) {
    return std::nullopt;
  }
  const auto red = Channel(text, 1);
  const auto green = Channel(text, 3);
  const auto blue = Channel(text, 5);
  const auto alpha = text.size() == kRgbaDigits ? Channel(text, 7) : kOpaque;
  if (!red || !green || !blue || !alpha) {
    return std::nullopt;
  }
  return Rgba{.red = *red, .green = *green, .blue = *blue, .alpha = *alpha};
}

}  // namespace

std::expected<double, std::string> ParseDecimal(std::string_view text) {
  if (text.size() > kMaxValueBytes) {
    return Problem("a decimal is longer than 64 bytes");
  }
  if (!IsDecimal(text)) {
    return Problem(Quoted(text) + " is not a decimal");
  }
  // The text is digits, at most one `-` and one `.`, so strtod reads all of
  // it as a plain number, and 64 bytes can't overflow a double.
  const std::string copy(text);
  return std::strtod(copy.c_str(), nullptr);
}

std::expected<Offset, std::string> ParseOffset(std::string_view text) {
  const bool percent = !text.empty() && text.back() == '%';
  const auto number = percent
                          ? DecimalIn(text.substr(0, text.size() - 1),
                                      -kMaxOffsetPercent, kMaxOffsetPercent)
                          : DecimalIn(text, -kMaxOffsetUnits, kMaxOffsetUnits);
  if (!number) {
    return Problem("offset " + Quoted(text) +
                   " is not a decimal from -8192 to 8192 or a percentage "
                   "from -100 to 100");
  }
  return Offset{.amount = *number, .percent = percent};
}

std::expected<Quantity, std::string> ParseSpacing(std::string_view text) {
  return ParseQuantity(text, kMaxSpacing, "spacing");
}

std::expected<Quantity, std::string> ParseDuration(std::string_view text) {
  return ParseQuantity(text, kMaxDurationMs, "duration");
}

ColourValue ParseColourValue(std::string_view text) {
  if (const auto rgba = HexColour(text)) {
    return {.name = {}, .rgba = rgba};
  }
  return {.name = std::string(text), .rgba = std::nullopt};
}

std::expected<AnimatedValue, std::string> ParseAnimated(AnimatedKind kind,
                                                        std::string_view text) {
  switch (kind) {
    case AnimatedKind::kColour:
      return AnimatedValue{ParseColourValue(text)};
    case AnimatedKind::kOpacity: {
      const auto opacity = DecimalIn(text, 0, kMaxOpacity);
      if (!opacity) {
        return Problem("opacity " + Quoted(text) +
                       " is not a decimal from 0 to 255");
      }
      return AnimatedValue{*opacity};
    }
    case AnimatedKind::kOffsets: {
      const std::size_t space = text.find(' ');
      const auto x = ParseOffset(text.substr(0, space));
      const auto y = space == std::string_view::npos
                         ? std::expected<Offset, std::string>(
                               Problem("two offsets need a space between"))
                         : ParseOffset(text.substr(space + 1));
      if (!x || !y) {
        return Problem("offsets " + Quoted(text) +
                       " are not two offsets with one space between");
      }
      return AnimatedValue{OffsetPair{.x = *x, .y = *y}};
    }
  }
  return Problem("unknown kind of value");
}

}  // namespace solibre::display::scene
