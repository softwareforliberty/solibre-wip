// An opaque color (image-editor R9).
#ifndef SOLIBRE_TOOLKIT_COLOR_H_
#define SOLIBRE_TOOLKIT_COLOR_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// An opaque color of 8-bit channels, which the color widgets show and edit.
struct SOLIBRE_TOOLKIT_EXPORT Color {
  /// The red channel, 0 to 255.
  std::uint8_t r = 0;
  /// The green channel, 0 to 255.
  std::uint8_t g = 0;
  /// The blue channel, 0 to 255.
  std::uint8_t b = 0;

  /// The color of a hex color: `rrggbb`, with or without a `#` before it
  /// and in either case. Any other text gives `Error::kColorInvalid`.
  [[nodiscard]] static std::expected<Color, Error> Parse(std::string_view text);
  /// The color as `#rrggbb`, two lowercase hex digits a channel.
  [[nodiscard]] std::string Hex() const;

  /// Whether the channels are equal.
  bool operator==(const Color &other) const = default;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_COLOR_H_
