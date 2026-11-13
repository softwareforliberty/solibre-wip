// Straight RGBA colours and the theme's colour syntax. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_COLOUR_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_COLOUR_H_

#include <cstdint>
#include <optional>
#include <string_view>

namespace solibre::display {

/// The alpha of a colour that hides what is beneath it.
inline constexpr std::uint8_t kOpaque = 255;

/// A colour of straight (not premultiplied) bytes.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value with a comparison.
struct Colour {
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
  std::uint8_t alpha = kOpaque;

  bool operator==(const Colour &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// `#rrggbb` or `#rrggbbaa`, in hex digits of either case.
[[nodiscard]] std::optional<Colour> ParseColour(std::string_view text);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_COLOUR_H_
