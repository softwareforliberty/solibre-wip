// The modifier keys held while a key is pressed or a click is made
// (toolkit-parts R3, R4).
#ifndef SOLIBRE_TOOLKIT_MODIFIERS_H_
#define SOLIBRE_TOOLKIT_MODIFIERS_H_

#include <cstdint>

namespace solibre::toolkit {

/// A modifier key.
enum class Modifier : std::uint8_t {
  /// The Super key, which the desktop's shortcuts use.
  kSuper = 1,
  /// Shift.
  kShift = 2,
  /// Alt.
  kAlt = 4,
  /// Ctrl.
  kCtrl = 8,
};

/// A set of the modifier keys held, as the worker sends them: a bit for each
/// of Super (1), Shift (2), Alt (4) and Ctrl (8).
class Modifiers {
 public:
  /// No modifier held.
  [[nodiscard]] static constexpr Modifiers None() { return Modifiers{0}; }
  /// The modifiers of the worker's four bits; any other bit is dropped.
  [[nodiscard]] static constexpr Modifiers FromBits(std::uint8_t bits) {
    return Modifiers{static_cast<std::uint8_t>(bits & kAll)};
  }

  /// Whether `modifier` is held.
  [[nodiscard]] constexpr bool Has(Modifier modifier) const {
    return (bits_ & static_cast<std::uint8_t>(modifier)) != 0;
  }
  /// These modifiers and `modifier`.
  [[nodiscard]] constexpr Modifiers With(Modifier modifier) const {
    return Modifiers{
        static_cast<std::uint8_t>(bits_ | static_cast<std::uint8_t>(modifier))};
  }
  /// Whether none is held.
  [[nodiscard]] constexpr bool IsNone() const { return bits_ == 0; }
  /// Whether Super, Alt or Ctrl is held, which Shift alone is not: the
  /// modifiers that make a press a command, not text.
  [[nodiscard]] constexpr bool HasCommand() const {
    return Has(Modifier::kSuper) || Has(Modifier::kAlt) || Has(Modifier::kCtrl);
  }

  /// Whether both hold the same modifiers.
  [[nodiscard]] constexpr bool operator==(const Modifiers &other) const =
      default;

 private:
  static constexpr std::uint8_t kAll = 15;

  explicit constexpr Modifiers(std::uint8_t bits) : bits_(bits) {}

  std::uint8_t bits_ = 0;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_MODIFIERS_H_
