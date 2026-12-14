#include <solibre/toolkit/color.h>

#include <array>

namespace solibre::toolkit {

namespace {

constexpr std::size_t kHexDigits = 6;
constexpr int kBase = 16;
constexpr int kLetterOffset = 10;

// The value of a hex digit, or -1.
int DigitValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + kLetterOffset;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + kLetterOffset;
  }
  return -1;
}

}  // namespace

std::expected<Color, Error> Color::Parse(std::string_view text) {
  if (!text.empty() && text.front() == '#') {
    text.remove_prefix(1);
  }
  if (text.size() != kHexDigits) {
    return std::unexpected(Error::kColorInvalid);
  }
  std::array<int, kHexDigits> digits{};
  for (std::size_t i = 0; i < kHexDigits; ++i) {
    digits[i] = DigitValue(text[i]);
    if (digits[i] < 0) {
      return std::unexpected(Error::kColorInvalid);
    }
  }
  const auto channel = [&digits](std::size_t at) {
    return static_cast<std::uint8_t>(digits[at] * kBase + digits[at + 1]);
  };
  return Color{channel(0), channel(2), channel(4)};
}

std::string Color::Hex() const {
  constexpr std::string_view kDigits = "0123456789abcdef";
  std::string out{'#'};
  for (const std::uint8_t channel : {r, g, b}) {
    out += kDigits[channel / kBase];
    out += kDigits[channel % kBase];
  }
  return out;
}

}  // namespace solibre::toolkit
