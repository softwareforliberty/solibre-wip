// The range, step and value of `SliderModel`, and what a press makes of them
// (canvas-slider R12 to R15, R18).
#include "slider_model.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <utility>
#include <variant>

#include <solibre/toolkit/error.h>

#include "mark_values.h"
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

std::expected<void, Error> SliderModel::SetMarks(std::optional<MarkForm> form) {
  if (form) {
    auto checked = CheckForm(*form, minimum_, maximum_);
    if (!checked) {
      return std::unexpected(checked.error());
    }
    // An empty list removes the marks (R32).
    const auto *list = std::get_if<MarkList>(&*checked);
    if (list != nullptr && list->values.empty()) {
      form.reset();
    } else {
      form = std::move(*checked);
    }
  }
  const bool was_locked = LockedMarks().has_value();
  form_ = std::move(form);
  SettleIfLocked(was_locked);
  return {};
}

void SliderModel::SetLocked(bool locked) {
  const bool was_locked = LockedMarks().has_value();
  lock_ = locked;
  SettleIfLocked(was_locked);
}

std::optional<MarkValues> SliderModel::Marks() const {
  if (!form_) {
    return std::nullopt;
  }
  return MarkValues(*form_, minimum_, maximum_);
}

std::optional<MarkValues> SliderModel::LockedMarks() const {
  auto marks = Marks();
  if (!lock_ || !marks || marks->Empty()) {
    return std::nullopt;
  }
  return marks;
}

void SliderModel::SettleIfLocked(bool was_locked) {
  if (was_locked || LockedMarks()) {
    value_ = Nearest(value_);
    anchor_.reset();
  }
}

std::optional<bool> SliderModel::Key(std::uint32_t keysym) {
  // Half the range, as a whole one may be wider than the largest double.
  const double half = (maximum_ / 2) - (minimum_ / 2);
  const double small = step_.value_or(half / (kSmallSteps / 2));
  const double large = std::max(half / (kLargeSteps / 2), step_.value_or(0));
  if (const auto marks = LockedMarks()) {
    return LockedKey(keysym, *marks, half / (kLargeSteps / 2));
  }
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

std::optional<bool> SliderModel::LockedKey(std::uint32_t keysym,
                                           const MarkValues &marks,
                                           double tenth) {
  // The mark value nearest to `away` from here, or `next` when that is here
  // (R34).
  const auto page = [this, &marks](double away, double next) {
    const double nearest = marks.Nearest(value_ + away);
    return nearest == value_ ? next : nearest;
  };
  switch (keysym) {
    case keysym::kLeft:
    case keysym::kDown:
      return Take(marks.Below(value_));
    case keysym::kPageDown:
      return Take(page(-tenth, marks.Below(value_)));
    case keysym::kPageUp:
      return Take(page(tenth, marks.Above(value_)));
    case keysym::kHome:
      return Take(marks.Lowest());
    case keysym::kEnd:
      return Take(marks.Highest());
    case keysym::kRight:
    case keysym::kUp:
      return Take(marks.Above(value_));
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
  if (const auto marks = LockedMarks()) {
    return marks->Nearest(number);
  }
  if (!step_) {
    return number;
  }
  // The whole steps either side of `number`; above the last, the maximum.
  const double half_step = *step_ / 2;
  const std::optional<double> steps =
      WholeMultiples(number, minimum_, half_step);
  // Too many steps to count are finer than a double tells apart here.
  if (!steps) {
    return number;
  }
  const double below = MultipleAt(*steps, minimum_, maximum_, half_step);
  const double above = MultipleAt(*steps + 1, minimum_, maximum_, half_step);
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
