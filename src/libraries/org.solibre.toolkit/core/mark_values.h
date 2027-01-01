// The values a slider's tick marks stand for (slider-follow-ups R29), and the
// whole multiples of an interval above a minimum, which a slider's step and
// its tick marks both count. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_MARK_VALUES_H_
#define SOLIBRE_TOOLKIT_CORE_MARK_VALUES_H_

#include <array>
#include <expected>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include <solibre/toolkit/error.h>

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// Marks every `interval` of the slider's values.
struct MarkInterval {
  double interval = 0;
};

/// Marks every `percentage` of the range; 100 is the whole range.
struct MarkPercentage {
  double percentage = 0;
};

/// `count` marks, both end marks counted.
struct MarkCount {
  int count = 0;
};

/// Marks at these values and no others.
struct MarkList {
  std::vector<double> values;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The way an app says where the marks come (R29).
using MarkForm =
    std::variant<MarkInterval, MarkPercentage, MarkCount, MarkList>;

/// `form` as a slider of `minimum` to `maximum` keeps it, a list sorted with
/// each value once, or `kOutOfRange` for what its form doesn't take (R2).
[[nodiscard]] std::expected<MarkForm, Error> CheckForm(const MarkForm &form,
                                                       double minimum,
                                                       double maximum);

/// The mark values of a checked form on a range, whether or not their marks
/// show.
class MarkValues {
 public:
  MarkValues(const MarkForm &form, double minimum, double maximum);

  /// Whether there is no mark value: a list with none within the range.
  [[nodiscard]] bool Empty() const;

  /// A list's values within the range, in order, or none for another form.
  [[nodiscard]] std::optional<std::span<const double>> Listed() const;

  /// The first and the last mark value.
  [[nodiscard]] double Lowest() const;
  [[nodiscard]] double Highest() const;

  /// The mark value nearest to `number`, the higher of two equally close, and
  /// the lowest or highest for a number past them.
  [[nodiscard]] double Nearest(double number) const;

  /// The next mark value below or above `value`, or `value` when there is
  /// none.
  [[nodiscard]] double Below(double value) const;
  [[nodiscard]] double Above(double value) const;

  /// How many intervals there are between the end marks, a part one at the
  /// maximum's end counted. A list has no intervals, so this, `Even` and
  /// `ShareAt` mean nothing for one: ask `Listed` first.
  [[nodiscard]] double Intervals() const;

  /// Whether the interval divides the range into a whole number of intervals.
  [[nodiscard]] bool Even() const;

  /// The share of the range, from 0 to 1, of the multiple `index`, which is 0
  /// to `Intervals()`.
  [[nodiscard]] double ShareAt(double index) const;

  /// The share of the range, from 0 to 1, below `value`, which is within it.
  [[nodiscard]] double ShareOfValue(double value) const;

 private:
  // The value of the multiple `index`, which is 0 to `Intervals()`.
  [[nodiscard]] double ValueAt(double index) const;
  // The mark values either side of `number`, two each way, in order.
  [[nodiscard]] std::array<double, 4> Around(double number) const;

  MarkForm form_;
  double minimum_;
  double maximum_;
  // How many intervals make up the range, as a number with a fraction.
  double ratio_;
};

/// How many whole multiples of twice `half_interval` above `minimum` lie at
/// or below `number`, or none when they are too many to count. Worked in
/// halves, so that no difference overflows.
[[nodiscard]] std::optional<double> WholeMultiples(double number,
                                                   double minimum,
                                                   double half_interval);

/// The `count`th multiple of twice `half_interval` above `minimum`, and no
/// more than `maximum`.
[[nodiscard]] double MultipleAt(double count, double minimum, double maximum,
                                double half_interval);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_MARK_VALUES_H_
