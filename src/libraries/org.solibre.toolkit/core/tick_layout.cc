// Leaves out the tick marks a track has no room for, and works out where the
// rest reach across the slider.
#include "tick_layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "mark_values.h"

namespace solibre::toolkit::detail {

namespace {

// The most intervals between the marks shown, one less than the most marks
// (R8).
constexpr int kMostIntervals = 100;

// How much closer than the closest distance two marks may be, in units, and
// how far from an end or the half of the range, as a share of it, a list's
// value still is the end or the middle; both for rounding.
constexpr double kDistanceSlack = 1e-6;
constexpr double kShareSlack = 1e-6;

// Whether marks `apart` units apart are far enough.
bool FarEnough(double apart, double distance) {
  return apart >= distance - kDistanceSlack;
}

// The marks of `shown` intervals, all of one length.
std::vector<ShownMark> Spread(int shown) {
  std::vector<ShownMark> marks;
  marks.reserve(static_cast<std::size_t>(shown) + 1);
  for (int i = 0; i <= shown; ++i) {
    marks.push_back({.share = static_cast<double>(i) / shown,
                     .middle = 2 * i == shown,
                     .end = i == 0 || i == shown});
  }
  return marks;
}

// The marks of an even interval: every kth, for the smallest k that divides
// the number of intervals, or half that number when there is a middle mark,
// and keeps both limits (R8).
std::vector<ShownMark> EvenMarks(double intervals, double track_length,
                                 double distance) {
  const bool has_middle = std::fmod(intervals, 2) == 0;
  // Counting down the intervals shown costs the same however many there are.
  const int most = static_cast<int>(
      std::min(intervals, static_cast<double>(kMostIntervals)));
  for (int shown = most; shown >= 2; --shown) {
    const bool divides =
        std::fmod(intervals, shown) == 0 && (!has_middle || shown % 2 == 0);
    if (divides && FarEnough(track_length / shown, distance)) {
      return Spread(shown);
    }
  }
  return Spread(1);
}

// How many of an uneven interval's `multiples` show when every `every`th one
// does: less the last when it is too close to the maximum's mark (R8).
double MultiplesShown(const MarkValues &values, double multiples, double every,
                      double track_length, double distance) {
  const double count = std::floor(multiples / every);
  const double last = values.ShareAt(count * every);
  return count > 0 && !FarEnough((1 - last) * track_length, distance)
             ? count - 1
             : count;
}

// The marks of an uneven interval: the ends and every kth multiple, for the
// smallest k that keeps both limits (R8).
std::vector<ShownMark> UnevenMarks(const MarkValues &values,
                                   double track_length, double distance) {
  const double multiples = values.Intervals() - 1;
  const double share = values.ShareAt(1);
  // The most multiples that show, beside the two ends.
  constexpr double kMostMultiples = kMostIntervals - 1;
  const auto shown = [&](double every) {
    return MultiplesShown(values, multiples, every, track_length, distance);
  };
  // Each k tried is the next smallest that can keep both limits. The first is
  // the smallest whose multiples are the distance apart and are at most one
  // more than may show.
  double every = std::max(
      {1.0, std::ceil((distance - kDistanceSlack) / (share * track_length)),
       std::floor(multiples / (kMostIntervals + 1)) + 1});
  if (shown(every) > kMostMultiples) {
    // That one more shows unless it is too close to the maximum's mark, which
    // it first is at this k.
    const double closest_share = (distance - kDistanceSlack) / track_length;
    every = std::max(
        every, std::floor((1 - closest_share) / (kMostIntervals * share)) + 1);
  }
  if (shown(every) > kMostMultiples) {
    // The first with no more multiples than may show.
    every = std::floor(multiples / kMostIntervals) + 1;
  }

  std::vector<ShownMark> marks = {{.share = 0, .end = true}};
  const int kept = static_cast<int>(shown(every));
  marks.reserve(static_cast<std::size_t>(kept) + 2);
  for (int i = 1; i <= kept; ++i) {
    marks.push_back({.share = values.ShareAt(i * every)});
  }
  marks.push_back({.share = 1, .end = true});
  return marks;
}

// The one of `marks`, of which there is one at least, at the share `at`,
// within a millionth of the range, or none.
ShownMark *MarkAt(std::vector<ShownMark> &marks, double at) {
  const auto nearest = std::ranges::min_element(
      marks, {},
      [at](const ShownMark &mark) { return std::abs(mark.share - at); });
  return std::abs(nearest->share - at) <= kShareSlack ? &*nearest : nullptr;
}

// The marks of a list's values: the lowest, the highest, the middle and then
// the rest from the lowest up, each when far enough from all taken before
// (R8).
std::vector<ShownMark> ListMarks(const MarkValues &values,
                                 std::span<const double> listed,
                                 double track_length, double distance) {
  std::vector<ShownMark> marks;
  marks.reserve(listed.size());
  for (const double value : listed) {
    marks.push_back({.share = values.ShareOfValue(value)});
  }
  if (marks.empty()) {
    return marks;
  }
  for (const double at : {0.0, 1.0}) {
    if (ShownMark *mark = MarkAt(marks, at)) {
      mark->end = true;
    }
  }
  // Flagged before any mark is copied, as the middle may be the lowest or the
  // highest too.
  constexpr double kHalf = 0.5;
  ShownMark *middle = MarkAt(marks, kHalf);
  if (middle != nullptr) {
    middle->middle = true;
  }
  std::vector<ShownMark> order = {marks.front(), marks.back()};
  if (middle != nullptr) {
    order.push_back(*middle);
  }
  order.insert(order.end(), marks.begin(), marks.end());

  std::vector<ShownMark> shown;
  for (const ShownMark &mark : order) {
    // A mark taken already is no distance from itself.
    const auto far = [&](const ShownMark &other) {
      return other.share != mark.share &&
             FarEnough(std::abs(other.share - mark.share) * track_length,
                       distance);
    };
    if (std::ranges::all_of(shown, far)) {
      shown.push_back(mark);
    }
  }
  std::ranges::sort(shown, {}, &ShownMark::share);
  return shown;
}

}  // namespace

TickAcross Across(const TickLook &look, double knob_size) {
  // How much longer a longer mark is (R11).
  constexpr double kExtra = 4;
  // The knob's center from the edge when not in the middle, as in a slider
  // with no marks (R12).
  constexpr double kOffCenter = kPlainSliderThickness / 2.0;
  const double longer = look.length + kExtra;
  TickAcross across = {
      .knob_center = std::nullopt,
      .start = (knob_size / 2) + look.gap,
      .middle_length = look.longer_middle ? longer : look.length,
      .end_length = look.longer_ends ? longer : look.length,
      .length = look.length};
  const double reach =
      across.start + std::max(across.middle_length, across.end_length);
  if (look.both_sides || look.centered) {
    across.thickness = 2 * reach;
  } else {
    across.thickness = kOffCenter + reach;
    across.knob_center = kOffCenter;
  }
  return across;
}

std::vector<ShownMark> ShownMarks(const MarkValues &values, double track_length,
                                  double distance) {
  if (track_length <= 0 || !FarEnough(track_length, distance)) {
    return {};
  }
  if (const auto listed = values.Listed()) {
    return ListMarks(values, *listed, track_length, distance);
  }
  // An interval too fine to count shows as many marks as ever show.
  if (!std::isfinite(values.Intervals())) {
    return EvenMarks(kMostIntervals, track_length, distance);
  }
  return values.Even() ? EvenMarks(values.Intervals(), track_length, distance)
                       : UnevenMarks(values, track_length, distance);
}

}  // namespace solibre::toolkit::detail
