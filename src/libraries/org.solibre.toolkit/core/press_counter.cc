#include "press_counter.h"

#include <cmath>
#include <cstdint>
#include <limits>

#include "drawing/geometry.h"

namespace solibre::display {

std::uint8_t PressCounter::Press(const PointF &at, std::int64_t now,
                                 double scale) {
  const double reach = kDoublePressUnits * scale;
  const bool again = last_ && now - last_->time <= kDoublePressMicroseconds &&
                     std::abs(at.x - last_->at.x) <= reach &&
                     std::abs(at.y - last_->at.y) <= reach;
  std::uint8_t count = 1;
  if (again && last_->count < std::numeric_limits<std::uint8_t>::max()) {
    count = static_cast<std::uint8_t>(last_->count + 1);
  } else if (again) {
    count = last_->count;
  }
  last_ = Last{.at = at, .time = now, .count = count};
  return count;
}

}  // namespace solibre::display
