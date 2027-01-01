// Checks each form of tick marks, and finds the mark values of one on a range,
// worked in halves so that no difference overflows.
#include "mark_values.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <expected>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <variant>
#include <vector>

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
bool Takes(const MarkList & /*form*/) { return true; }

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
double RatioOf(const MarkList & /*form*/, double /*half_range*/) { return 0; }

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
double ShareOf(const MarkList & /*form*/, double /*index*/,
               double /*half_range*/) {
  return 0;
}

// Half the range, which is finite where a whole range may overflow.
double HalfOf(double minimum, double maximum) {
  return (maximum / 2) - (minimum / 2);
}

// How far from a whole number of intervals the maximum may be and still end
// one (R3, "Mark values").
constexpr double kWholeIntervalSlack = 1e-6;

// The most different values a list holds (R2).
constexpr std::size_t kMostValues = 101;

// A list in order with each value once, or none for one a slider of `minimum`
// to `maximum` doesn't take (R2).
std::optional<MarkList> Tidied(std::vector<double> values, double minimum,
                               double maximum) {
  // Never true of a NaN.
  const auto within = [minimum, maximum](double value) {
    return value >= minimum && value <= maximum;
  };
  if (!std::ranges::all_of(values, within)) {
    return std::nullopt;
  }
  std::ranges::sort(values);
  const auto repeats = std::ranges::unique(values);
  values.erase(repeats.begin(), repeats.end());
  if (values.size() > kMostValues) {
    return std::nullopt;
  }
  return MarkList{std::move(values)};
}

}  // namespace

std::expected<MarkForm, Error> CheckForm(const MarkForm &form, double minimum,
                                         double maximum) {
  if (const auto *list = std::get_if<MarkList>(&form)) {
    auto tidied = Tidied(list->values, minimum, maximum);
    if (!tidied) {
      return std::unexpected(Error::kOutOfRange);
    }
    return std::move(*tidied);
  }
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

bool MarkValues::Empty() const {
  const auto listed = Listed();
  return listed && listed->empty();
}

std::optional<std::span<const double>> MarkValues::Listed() const {
  const auto *list = std::get_if<MarkList>(&form_);
  if (list == nullptr) {
    return std::nullopt;
  }
  // The list is in order, so those within the range are side by side.
  const auto first = std::ranges::lower_bound(list->values, minimum_);
  const auto end = std::ranges::upper_bound(list->values, maximum_);
  return std::span<const double>(first, end);
}

double MarkValues::Lowest() const {
  const auto listed = Listed();
  return listed && !listed->empty() ? listed->front() : minimum_;
}

double MarkValues::Highest() const {
  const auto listed = Listed();
  return listed && !listed->empty() ? listed->back() : maximum_;
}

double MarkValues::Nearest(double number) const {
  const double within = std::clamp(number, Lowest(), Highest());
  double nearest = Lowest();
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
  return MultipleAt(1, minimum_, maximum_, from_minimum);
}

std::array<double, 4> MarkValues::Around(double number) const {
  if (const auto listed = Listed(); listed && !listed->empty()) {
    const auto at = std::ranges::lower_bound(*listed, number);
    const std::ptrdiff_t from = (at - listed->begin()) - 2;
    const std::ptrdiff_t last = std::ssize(*listed) - 1;
    std::array<double, 4> near{};
    std::ptrdiff_t index = from;
    for (double &value : near) {
      value = (*listed)[static_cast<std::size_t>(
          std::clamp<std::ptrdiff_t>(index, 0, last))];
      ++index;
    }
    return near;
  }
  // An interval too fine to count allows every number, as such a step does.
  if (!std::isfinite(ratio_)) {
    return {number, number, number, number};
  }
  const double below = std::floor(ShareOfValue(number) * ratio_);
  std::array<double, 4> values{};
  double index = below - 1;
  for (double &value : values) {
    value = ValueAt(std::clamp(index, 0.0, Intervals()));
    index += 1;
  }
  return values;
}

double MarkValues::Below(double value) const {
  const auto around = Around(value);
  // In order, so the last one below is the nearest.
  const auto from_last = around | std::views::reverse;
  const auto at = std::ranges::find_if(
      from_last, [value](double other) { return other < value; });
  return at != from_last.end() ? *at : value;
}

double MarkValues::Above(double value) const {
  const auto around = Around(value);
  const auto *const at = std::ranges::find_if(
      around, [value](double other) { return other > value; });
  return at != around.end() ? *at : value;
}

double MarkValues::Intervals() const {
  return Even() ? std::round(ratio_) : std::floor(ratio_) + 1;
}

bool MarkValues::Even() const {
  const double whole = std::round(ratio_);
  return whole >= 1 && std::abs(ratio_ - whole) <= kWholeIntervalSlack;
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

double MarkValues::ShareOfValue(double value) const {
  return ((value / 2) - (minimum_ / 2)) / HalfOf(minimum_, maximum_);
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
