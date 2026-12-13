// The scene's property values, parsed once when a message arrives: the
// decimals, offsets, spacings, durations, colours and animated values of
// [Scene nodes], [Tokens] and `animate`. Pure. Every number a parser gives
// is finite and inside its range.
#ifndef SOLIBRE_DISPLAY_SCENE_VALUES_H_
#define SOLIBRE_DISPLAY_SCENE_VALUES_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace solibre::display::scene {

/// A decimal: an optional `-`, one or more ASCII digits, then optionally `.`
/// and one or more digits. No `+`, exponent, space, `nan` or `inf`, and at
/// most `kMaxValueBytes` bytes. The problem is the worker's protocol error.
[[nodiscard]] std::expected<double, std::string> ParseDecimal(
    std::string_view text);

/// An offset: units, or a share of the parent's box.
struct Offset {
  double amount = 0;
  bool percent = false;

  friend bool operator==(const Offset &, const Offset &) = default;
};

/// A decimal from -8192 to 8192 in units, or `<p>%`, `p` a decimal from -100
/// to 100.
[[nodiscard]] std::expected<Offset, std::string> ParseOffset(
    std::string_view text);

/// A value that is a name of the theme (a role or a token, kept for the
/// worker to resolve at drawing time), or else a number.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that its parsers give and the worker reads.
struct Quantity {
  std::string name;
  double number = 0;

  /// Whether this is a name; a number has none.
  [[nodiscard]] bool IsName() const { return !name.empty(); }

  friend bool operator==(const Quantity &, const Quantity &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A name, or a decimal from 0 to 1,000 units.
[[nodiscard]] std::expected<Quantity, std::string> ParseSpacing(
    std::string_view text);

/// A name, or a decimal from 0 to 10,000 milliseconds.
[[nodiscard]] std::expected<Quantity, std::string> ParseDuration(
    std::string_view text);

/// A colour's red, green, blue and alpha.
struct Rgba {
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
  std::uint8_t alpha = 0;

  friend bool operator==(const Rgba &, const Rgba &) = default;
};

/// A colour as the app wrote it: `#rrggbb` or `#rrggbbaa`, else a name for the
/// worker to resolve, which gives a transparent colour when the theme has
/// none by it ([Tokens]).
struct ColourValue {
  std::string name;
  std::optional<Rgba> rgba;

  friend bool operator==(const ColourValue &, const ColourValue &) = default;
};

/// What `text` says as a colour. Any text is one, so this never fails.
[[nodiscard]] ColourValue ParseColourValue(std::string_view text);

/// What kind of value an animated property takes.
enum class AnimatedKind : std::uint8_t {
  kColour,   ///< `fill`, `border` and `colour`.
  kOpacity,  ///< `opacity`.
  kOffsets,  ///< `offset`: x then y.
};

/// Two offsets, x then y.
struct OffsetPair {
  Offset x;
  Offset y;

  friend bool operator==(const OffsetPair &, const OffsetPair &) = default;
};

/// The end of an animation: a colour, an opacity from 0 to 255, or offsets.
using AnimatedValue = std::variant<ColourValue, double, OffsetPair>;

/// `from` or `to` of an `animate` for a property of that kind: a colour; a
/// decimal from 0 to 255; or two offsets with one space between.
[[nodiscard]] std::expected<AnimatedValue, std::string> ParseAnimated(
    AnimatedKind kind, std::string_view text);

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_VALUES_H_
