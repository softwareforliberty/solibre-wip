#include "mark_values.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <expected>
#include <optional>
#include <variant>

#include <solibre/toolkit/error.h>

namespace solibre::toolkit::detail {

namespace {

// Whether `amount` is finite and above 0, halves included: the marks are
// worked in halves, which the smallest double doesn't have.
bool IsAmount(double amount) { return std::isfinite(amount) && amount / 2 > 0; }

// Whether a form's own number or numbers are ones it takes (R2).
bool Takes(const MarkInterval &form) { return IsAmount(form.interval); }
bool Takes(const MarkPercentage &form) { return IsAmount(form.percentage); }
bool Takes(const MarkCount &form) { return form.count >= 2; }

// What a percentage of the whole range is.
constexpr double kWhole = 100;

// How many intervals of a form make up a range of twice `half_range`, as a
// number with a fraction; infinite for an interval too fine to count.
double RatioOf(const MarkInterval &form, double half_range) {
  return half_range / (form.interval / 2);
}
double RatioOf(const MarkPercentage &form, double /*half_range*/) {
  return kWhole / form.percentage;
}
double RatioOf(const MarkCount &form, double /*half_range*/) {
  return form.count - 1;
}

// The share of that range below a form's `index`th multiple, worked out from
// the index and the app's own number, never by adding up.
double ShareOf(const MarkInterval &form, double index, double half_range) {
  return index * (form.interval / 2) / half_range;
}
double ShareOf(const MarkPercentage &form, double index,
               double /*half_range*/) {
  return index * form.percentage / kWhole;
}
double ShareOf(const MarkCount &form, double index, double /*half_range*/) {
  return index / (form.count - 1);
}

// Half the range, which is finite where a whole range may overflow.
double HalfOf(double minimum, double maximum) {
  return (maximum / 2) - (minimum / 2);
}

// How far from a whole number of intervals the maximum may be and still end
// one (R3, "Mark values").
constexpr double kMillionth = 1e-6;

}  // namespace

std::expected<MarkForm, Error> CheckForm(const MarkForm &form,
                                         double /*minimum*/,
                                         double /*maximum*/) {
  if (!std::visit([](const auto &one) { return Takes(one); }, form)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return form;
}

MarkValues::MarkValues(const MarkForm &form, double minimum, double maximum)
    : form_(form),
      minimum_(minimum),
      maximum_(maximum),
      ratio_(std::visit(
          [half_range = HalfOf(minimum, maximum)](const auto &one) {
            return RatioOf(one, half_range);
          },
          form)) {}

double MarkValues::Lowest() const { return minimum_; }

double MarkValues::Highest() const { return maximum_; }

double MarkValues::Nearest(double number) const {
  const double within = std::clamp(number, minimum_, maximum_);
  double nearest = minimum_;
  // In order, so the higher of two equally close wins.
  for (const double value : Around(within)) {
    if (std::abs(value - within) <= std::abs(nearest - within)) {
      nearest = value;
    }
  }
  return nearest;
}

double MarkValues::ValueAt(double index) const {
  if (index >= Intervals()) {
    return maximum_;
  }
  if (const auto *interval = std::get_if<MarkInterval>(&form_)) {
    return MultipleAt(index, minimum_, maximum_, interval->interval / 2);
  }
  const double from_minimum = HalfOf(minimum_, maximum_) * ShareAt(index);
  return std::min(2 * ((minimum_ / 2) + from_minimum), maximum_);
}

std::array<double, 4> MarkValues::Around(double number) const {
  // An interval too fine to count allows every number, as such a step does.
  if (!std::isfinite(ratio_)) {
    return {number, number, number, number};
  }
  const double share =
      ((number / 2) - (minimum_ / 2)) / HalfOf(minimum_, maximum_);
  const double below = std::floor(share * ratio_);
  std::array<double, 4> values{};
  double index = below - 1;
  for (double &value : values) {
    value = ValueAt(std::clamp(index, 0.0, Intervals()));
    index += 1;
  }
  return values;
}

double MarkValues::Below(double value) const {
  double next = value;
  // In order, so the last one below is the nearest.
  for (const double other : Around(value)) {
    if (other < value) {
      next = other;
    }
  }
  return next;
}

double MarkValues::Above(double value) const {
  for (const double other : Around(value)) {
    if (other > value) {
      return other;
    }
  }
  return value;
}

double MarkValues::Intervals() const {
  return Even() ? std::round(ratio_) : std::floor(ratio_) + 1;
}

bool MarkValues::Even() const {
  const double whole = std::round(ratio_);
  return whole >= 1 && std::abs(ratio_ - whole) <= kMillionth;
}

double MarkValues::ShareAt(double index) const {
  if (index >= Intervals()) {
    return 1;
  }
  return std::visit(
      [this, index](const auto &one) {
        return ShareOf(one, index, HalfOf(minimum_, maximum_));
      },
      form_);
}

std::optional<double> WholeMultiples(double number, double minimum,
                                     double half_interval) {
  const double count =
      std::floor(((number / 2) - (minimum / 2)) / half_interval);
  if (!std::isfinite(count)) {
    return std::nullopt;
  }
  return count;
}

double MultipleAt(double count, double minimum, double maximum,
                  double half_interval) {
  return std::min(2 * ((minimum / 2) + (count * half_interval)), maximum);
}

}  // namespace solibre::toolkit::detail
