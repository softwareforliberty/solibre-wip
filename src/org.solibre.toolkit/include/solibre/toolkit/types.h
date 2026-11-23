// The plain values of the toolkit's calls, in logical units (toolkit-demo R51):
// typed, so that no call takes a string the scene has to parse.
#ifndef SOLIBRE_TOOLKIT_TYPES_H_
#define SOLIBRE_TOOLKIT_TYPES_H_

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>

namespace solibre::toolkit {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A width and a height, in logical units.
struct Size {
  /// The width.
  int width = 0;
  /// The height.
  int height = 0;

  /// Whether both sides are equal.
  bool operator==(const Size &other) const = default;
};

/// A width or a height: `auto`, which is the content's size, or units.
struct Length {
  /// `auto`: the content's size.
  static constexpr Length Auto() { return Length{true, 0}; }
  /// `units` logical units.
  static constexpr Length Units(int units) { return Length{false, units}; }

  /// Whether the length is `auto`.
  bool is_auto = true;
  /// The units, when the length is not `auto`.
  int units = 0;

  /// Whether both lengths are the same.
  bool operator==(const Length &other) const = default;
};

/// One axis of an offset: a decimal in logical units, or a decimal percentage
/// of the parent's box less its padding.
struct Offset {
  /// `amount` logical units.
  static constexpr Offset Units(double amount) { return Offset{amount, false}; }
  /// `amount` percent of the parent's box.
  static constexpr Offset Percent(double amount) {
    return Offset{amount, true};
  }

  /// The units, or the percentage.
  double amount = 0;
  /// Whether `amount` is a percentage.
  bool percent = false;

  /// Whether both offsets are the same.
  bool operator==(const Offset &other) const = default;
};

/// How long a transition or an animation takes: a duration role or token of
/// the theme, or milliseconds.
struct Duration {
  /// The theme's role or token `role`, such as `motion.fade`.
  static Duration Role(std::string role) {
    return Duration{std::move(role), std::chrono::milliseconds{0}};
  }
  /// `time` milliseconds.
  static Duration Milliseconds(std::chrono::milliseconds time) {
    return Duration{{}, time};
  }

  /// The role or token, or empty when the duration is in milliseconds.
  std::string role;
  /// The milliseconds, when `role` is empty.
  std::chrono::milliseconds time{0};

  /// Whether both durations are the same.
  bool operator==(const Duration &other) const = default;
};

/// How a transition or an animation eases its change over its duration.
enum class Easing : std::uint8_t {
  /// At a constant rate.
  kLinear,
  /// Slowly at first.
  kEaseIn,
  /// Slowly at the end.
  kEaseOut,
  /// Slowly at both ends.
  kEaseInOut,
};

/// What a transition or an animation moves.
enum class Property : std::uint8_t {
  /// A box's fill colour.
  kFill,
  /// A box's border colour.
  kBorder,
  /// A text's colour.
  kColour,
  /// A widget's opacity, and its children's.
  kOpacity,
  /// A widget's offset.
  kOffset,
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TYPES_H_
