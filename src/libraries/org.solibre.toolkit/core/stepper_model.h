// A stepper's range and value (basic-widgets, Stepper): every rule of its
// numbers that needs no node. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_STEPPER_MODEL_H_
#define SOLIBRE_TOOLKIT_CORE_STEPPER_MODEL_H_

#include <cstdint>
#include <expected>
#include <string>

#include <solibre/toolkit/error.h>

#include "decimals.h"

namespace solibre::toolkit::detail {

/// The numbers a stepper holds, 0 of 0 to 100 by steps of 1 with no places
/// until the app sets them.
class StepperModel {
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
  /// The value.
  [[nodiscard]] double Value() const;
  /// The value's text, with exactly its places.
  [[nodiscard]] std::string Text() const;

 private:
  // The greatest value until the app sets a range.
  static constexpr std::int64_t kFirstGreatest = 100;

  // The range and the value, all at the value's places.
  Decimal least_;
  Decimal greatest_{.count = kFirstGreatest};
  Decimal value_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_STEPPER_MODEL_H_
