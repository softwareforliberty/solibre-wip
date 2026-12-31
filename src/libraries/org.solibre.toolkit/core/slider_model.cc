// The range, step and value of `SliderModel` (canvas-slider R12).
#include "slider_model.h"

#include <algorithm>
#include <cmath>
#include <expected>
#include <optional>

#include <solibre/toolkit/error.h>

namespace solibre::toolkit::detail {

namespace {

// Whether `minimum` to `maximum` is a range a slider can have.
bool IsRange(double minimum, double maximum) {
  return std::isfinite(minimum) && std::isfinite(maximum) && minimum < maximum;
}

// Whether `value` is within `minimum` to `maximum`; never true of a NaN.
bool IsWithin(double value, double minimum, double maximum) {
  return value >= minimum && value <= maximum;
}

}  // namespace

std::expected<SliderModel, Error> SliderModel::Make(double minimum,
                                                    double maximum,
                                                    double value) {
  if (!IsRange(minimum, maximum) || !IsWithin(value, minimum, maximum)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return SliderModel(minimum, maximum, value);
}

std::expected<void, Error> SliderModel::SetRange(double minimum,
                                                 double maximum) {
  if (!IsRange(minimum, maximum) || (step_ && maximum - minimum < *step_)) {
    return std::unexpected(Error::kOutOfRange);
  }
  minimum_ = minimum;
  maximum_ = maximum;
  value_ = Nearest(std::clamp(value_, minimum_, maximum_));
  return {};
}

std::expected<void, Error> SliderModel::SetStep(std::optional<double> step) {
  if (step &&
      (!std::isfinite(*step) || *step <= 0 || *step > maximum_ - minimum_)) {
    return std::unexpected(Error::kOutOfRange);
  }
  step_ = step;
  value_ = Nearest(value_);
  return {};
}

double SliderModel::Share() const {
  // Halved, so a range wider than the largest double doesn't overflow.
  return ((value_ / 2) - (minimum_ / 2)) / ((maximum_ / 2) - (minimum_ / 2));
}

double SliderModel::Nearest(double number) const {
  if (!step_) {
    return number;
  }
  // The whole steps either side of `number`; above the last, the maximum.
  const double steps = std::floor((number - minimum_) / *step_);
  const double below = std::min(minimum_ + (steps * *step_), maximum_);
  const double above = std::min(minimum_ + ((steps + 1) * *step_), maximum_);
  return number - below < above - number ? below : above;
}

std::expected<void, Error> SliderModel::SetValue(double value) {
  if (!IsWithin(value, minimum_, maximum_)) {
    return std::unexpected(Error::kOutOfRange);
  }
  value_ = Nearest(value);
  return {};
}

}  // namespace solibre::toolkit::detail
