#include "colour.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <system_error>

namespace solibre::display {
namespace {

constexpr std::size_t kRgbLength = 7;   // `#` and six digits
constexpr std::size_t kRgbaLength = 9;  // `#` and eight digits
constexpr int kHexBase = 16;

// One byte from exactly two hex digits.
std::optional<std::uint8_t> ParseByte(std::string_view digits) {
  std::uint8_t value = 0;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const char *end = digits.data() + digits.size();
  const auto [stop, error] =
      std::from_chars(digits.data(), end, value, kHexBase);
  if (error != std::errc() || stop != end) {
    return std::nullopt;
  }
  return value;
}

}  // namespace

std::optional<Colour> ParseColour(std::string_view text) {
  if ((text.size() != kRgbLength && text.size() != kRgbaLength) ||
      text.front() != '#') {
    return std::nullopt;
  }
  std::array<std::uint8_t, 4> channels = {0, 0, 0, kOpaque};
  for (std::size_t i = 0; 1 + 2 * i < text.size(); ++i) {
    const auto byte = ParseByte(text.substr(1 + 2 * i, 2));
    if (!byte) {
      return std::nullopt;
    }
    channels.at(i) = *byte;
  }
  return Colour{.red = channels[0],
                .green = channels[1],
                .blue = channels[2],
                .alpha = channels[3]};
}

}  // namespace solibre::display
