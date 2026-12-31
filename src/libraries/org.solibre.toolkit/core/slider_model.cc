// The range, step and value of `SliderModel`, and what a press makes of them
// (canvas-slider R12 to R15, R18).
#include "slider_model.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>

#include <solibre/toolkit/error.h>

#include "scene/keysyms.h"

namespace solibre::toolkit::detail {

namespace keysym = display::keysym;

namespace {

// How many of a key's amounts with no step make up the range: the small
// amount's 1% and the large one's 10% (R16).
constexpr double kSmallSteps = 100;
constexpr double kLargeSteps = 10;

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
                                                    double value,
                                                    SliderAxis axis) {
  if (!IsRange(minimum, maximum) || !IsWithin(value, minimum, maximum)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return SliderModel(minimum, maximum, value, axis);
}

std::expected<void, Error> SliderModel::SetRange(double minimum,
                                                 double maximum) {
  if (!IsRange(minimum, maximum) || (step_ && maximum - minimum < *step_)) {
    return std::unexpected(Error::kOutOfRange);
  }
  minimum_ = minimum;
  maximum_ = maximum;
  value_ = Nearest(std::clamp(value_, minimum_, maximum_));
  anchor_.reset();
  return {};
}

std::expected<void, Error> SliderModel::SetStep(std::optional<double> step) {
  // `Nearest` counts in half steps, which the smallest double doesn't have.
  if (step && (!std::isfinite(*step) || *step / 2 <= 0 ||
               *step > maximum_ - minimum_)) {
    return std::unexpected(Error::kOutOfRange);
  }
  step_ = step;
  value_ = Nearest(value_);
  anchor_.reset();
  return {};
}

std::optional<bool> SliderModel::Key(std::uint32_t keysym) {
  // Half the range, as a whole one may be wider than the largest double.
  const double half = (maximum_ / 2) - (minimum_ / 2);
  const double small = step_.value_or(half / (kSmallSteps / 2));
  const double large = std::max(half / (kLargeSteps / 2), step_.value_or(0));
  switch (keysym) {
    case keysym::kLeft:
    case keysym::kDown:
      return MoveValueTo(value_ - small);
    case keysym::kPageDown:
      return MoveValueTo(value_ - large);
    case keysym::kPageUp:
      return MoveValueTo(value_ + large);
    case keysym::kHome:
      return MoveValueTo(minimum_);
    case keysym::kEnd:
      return MoveValueTo(maximum_);
    case keysym::kRight:
    case keysym::kUp:
      return MoveValueTo(value_ + small);
    default:
      return std::nullopt;
  }
}

bool SliderModel::MoveValueTo(double number) {
  return Take(Nearest(std::clamp(number, minimum_, maximum_)));
}

double SliderModel::FromMinimum(double place, double length) const {
  return axis_ == SliderAxis::kVertical ? length - place : place;
}

bool SliderModel::Press(double place, double length, double off_center) {
  const double along = FromMinimum(place, length);
  const double center = (kKnobLength / 2) + (Share() * (length - kKnobLength));
  // The knob is round, so the press is on it within its radius.
  const bool on_knob =
      std::hypot(along - center, off_center) <= kKnobLength / 2;
  grab_ = on_knob ? along - center : 0;
  const bool changed = !on_knob && MoveKnobTo(along, length);
  anchor_ = Anchor{.place = place, .value = value_};
  return changed;
}

bool SliderModel::Drag(double place, double length) {
  if (!grab_) {
    return false;
  }
  if (anchor_ && place == anchor_->place) {
    return Take(anchor_->value);
  }
  return MoveKnobTo(FromMinimum(place, length) - *grab_, length);
}

bool SliderModel::Take(double value) {
  const double before = value_;
  value_ = value;
  return value != before;
}

bool SliderModel::Release(double place, double length) {
  const bool changed = Drag(place, length);
  grab_.reset();
  return changed;
}

bool SliderModel::MoveKnobTo(double center, double length) {
  // A slider no longer than its knob has no track to move it along (R15).
  if (length <= kKnobLength) {
    return false;
  }
  const double share = std::clamp(
      (center - (kKnobLength / 2)) / (length - kKnobLength), 0.0, 1.0);
  return Take(Nearest(std::lerp(minimum_, maximum_, share)));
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
  // Worked in halves, so that no difference overflows.
  const double half_step = *step_ / 2;
  const double steps = std::floor(((number / 2) - (minimum_ / 2)) / half_step);
  // Too many steps to count are finer than a double tells apart here.
  if (!std::isfinite(steps)) {
    return number;
  }
  const auto allowed = [this, half_step](double count) {
    return std::min(2 * ((minimum_ / 2) + (count * half_step)), maximum_);
  };
  const double below = allowed(steps);
  const double above = allowed(steps + 1);
  return number - below < above - number ? below : above;
}

std::expected<void, Error> SliderModel::SetValue(double value) {
  if (!IsWithin(value, minimum_, maximum_)) {
    return std::unexpected(Error::kOutOfRange);
  }
  value_ = Nearest(value);
  anchor_.reset();
  return {};
}

}  // namespace solibre::toolkit::detail
