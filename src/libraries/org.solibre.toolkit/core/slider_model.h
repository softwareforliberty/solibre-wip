// The rules of a slider's value (canvas-slider R12 to R16): its range and
// step, and what the app's calls and the user's input make of the value. The
// app holds it, and the worker only draws it (R1). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_SLIDER_MODEL_H_
#define SOLIBRE_TOOLKIT_CORE_SLIDER_MODEL_H_

#include <expected>
#include <optional>

#include <solibre/toolkit/error.h>

namespace solibre::toolkit::detail {

class SliderModel {
 public:
  /// A slider at `value` of `minimum` to `maximum`, with no step. Gives
  /// `kOutOfRange` when a number isn't finite, the minimum isn't below the
  /// maximum, or the value is outside them.
  [[nodiscard]] static std::expected<SliderModel, Error> Make(double minimum,
                                                              double maximum,
                                                              double value);

  /// Sets the range; the value moves to the nearest allowed one. Gives
  /// `kOutOfRange`, and changes nothing, when a number isn't finite, the
  /// minimum isn't below the maximum, or the range is smaller than the step.
  [[nodiscard]] std::expected<void, Error> SetRange(double minimum,
                                                    double maximum);

  /// Sets the step, or removes it with none; the value moves to the nearest
  /// allowed one. Gives `kOutOfRange`, and changes nothing, for a step that
  /// isn't finite, isn't above 0, or is above the maximum less the minimum.
  [[nodiscard]] std::expected<void, Error> SetStep(std::optional<double> step);

  /// Sets the value, to the nearest allowed one. Gives `kOutOfRange`, and
  /// changes nothing, for a value outside the range or not finite.
  [[nodiscard]] std::expected<void, Error> SetValue(double value);

  [[nodiscard]] double Value() const { return value_; }

  /// The value's share of the range, from 0 at the minimum to 1 at the
  /// maximum.
  [[nodiscard]] double Share() const;

 private:
  SliderModel(double minimum, double maximum, double value)
      : minimum_(minimum), maximum_(maximum), value_(value) {}

  // The allowed value nearest to `number`.
  [[nodiscard]] double Nearest(double number) const;

  double minimum_;
  double maximum_;
  double value_;
  std::optional<double> step_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_SLIDER_MODEL_H_
