// The whole multiples of an interval above a minimum, which a slider's step
// and its tick marks both count. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_MARK_VALUES_H_
#define SOLIBRE_TOOLKIT_CORE_MARK_VALUES_H_

#include <optional>

namespace solibre::toolkit::detail {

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
