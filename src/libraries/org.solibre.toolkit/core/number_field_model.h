// A number field's range, value and typed text (basic-widgets, NumberField):
// every rule of its numbers that needs no node. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_NUMBER_FIELD_MODEL_H_
#define SOLIBRE_TOOLKIT_CORE_NUMBER_FIELD_MODEL_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>

#include "decimals.h"

namespace solibre::toolkit::detail {

/// The way a step moves a number field's value.
enum class StepDirection : unsigned char { kUp, kDown };

/// The numbers a number field holds, 0 of 0 to 100 by steps of 1 with no places
/// until the app sets them.
class NumberFieldModel {
 public:
  /// Sets the least and greatest value, the step and the places, rounding all
  /// but the places to them; the value is rounded to the new places, then
  /// moved to the nearest limit when outside. `kOutOfRange`, changing
  /// nothing, as the spec's Limits say.
  [[nodiscard]] std::expected<void, Error> SetRange(double least,
                                                    double greatest,
                                                    double step, int places);
  /// Sets the value, rounded to the places. `kOutOfRange`, changing nothing,
  /// for one that is not finite or is outside the range once rounded.
  [[nodiscard]] std::expected<void, Error> SetValue(double value);
  /// The value, or what a commit would make it while there is typed text.
  [[nodiscard]] double Value() const;
  /// The typed text, or the value's text, with exactly its places.
  [[nodiscard]] std::string Text() const;

  /// Holds `text` as what the user has typed, until it is committed or the
  /// app sets the value or the range.
  void Typed(std::string text);
  /// Takes the typed text as the value: a number is rounded and moved to the
  /// nearest limit, other text leaves the value. Whether the value differs
  /// from the one committed before.
  [[nodiscard]] bool Commit();
  /// Commits, then moves the value one step, stopping at the limit. Whether
  /// the value differs from the one committed before the call.
  [[nodiscard]] bool Step(StepDirection direction);
  /// Whether the value, as `Value` reads it, is short of the limit that way.
  [[nodiscard]] bool CanStep(StepDirection direction) const;

 private:
  // The greatest value until the app sets a range.
  static constexpr std::int64_t kFirstGreatest = 100;

  // The value as `Value` reads it.
  [[nodiscard]] Decimal Read() const;

  // The range, the step and the value, all at the value's places.
  Decimal least_;
  Decimal greatest_{.count = kFirstGreatest};
  Decimal step_{.count = 1};
  Decimal value_;
  // What the user has typed and no commit has taken.
  std::optional<std::string> typed_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_NUMBER_FIELD_MODEL_H_
