// How many presses in a row a left press is (toolkit-demo R32, text-editor
// R6): within 500 ms of the last press by event time and 4 units from it in
// both axes, it is that press's count plus one. Shared by fields and text
// areas. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PRESS_COUNTER_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PRESS_COUNTER_H_

#include <cstdint>
#include <optional>

#include "drawing/geometry.h"

namespace solibre::display {

/// R32's double press: within this many microseconds and units.
inline constexpr std::int64_t kDoublePressMicroseconds = 500'000;
inline constexpr double kDoublePressUnits = 4.0;

class PressCounter {
 public:
  /// The count of a press at `at` device pixels at `now` microseconds, where
  /// `scale` device pixels are a unit. It saturates at 255.
  [[nodiscard]] std::uint8_t Press(const PointF &at, std::int64_t now,
                                   double scale);

  /// Forgets the last press, so the next one counts 1.
  void Reset() { last_.reset(); }

 private:
  struct Last {
    PointF at;
    std::int64_t time = 0;
    std::uint8_t count = 0;
  };
  std::optional<Last> last_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PRESS_COUNTER_H_
