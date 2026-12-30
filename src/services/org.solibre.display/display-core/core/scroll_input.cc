#include "scroll_input.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "drawing/geometry.h"
#include "input_events.h"

namespace solibre::display {

std::int32_t RoundedToI32(double value) {
  if (std::isnan(value)) {
    return 0;
  }
  constexpr auto kLow =
      static_cast<double>(std::numeric_limits<std::int32_t>::min());
  constexpr auto kHigh =
      static_cast<double>(std::numeric_limits<std::int32_t>::max());
  return static_cast<std::int32_t>(std::clamp(std::round(value), kLow, kHigh));
}

Scroll WheelScroll(double dx, double dy) {
  return {.source = ScrollSource::kWheel,
          .dx = RoundedToI32(dx),
          .dy = RoundedToI32(dy),
          .stop = false};
}

Scroll PointScroll(ScrollSource source, double dx, double dy) {
  const bool lifted = source == ScrollSource::kFinger && dx == 0 && dy == 0;
  return {.source = source,
          .dx = RoundedToI32(dx * kPointsPerUnit),
          .dy = RoundedToI32(dy * kPointsPerUnit),
          .stop = lifted};
}

}  // namespace solibre::display
