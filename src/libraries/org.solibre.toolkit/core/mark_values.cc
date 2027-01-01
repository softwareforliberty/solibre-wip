#include "mark_values.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace solibre::toolkit::detail {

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
