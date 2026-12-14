#include "slider_track.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "keysyms.h"

namespace solibre::display {
namespace {

double D(int value) { return static_cast<double>(value); }

}  // namespace

double SliderFirst() { return kSliderKnobRadius; }

double SliderLast(double width) {
  return std::max(SliderFirst(), width - kSliderKnobRadius);
}

int SliderValueAt(double x, double width, int min, int max) {
  const double first = SliderFirst();
  const double last = SliderLast(width);
  if (last <= first) {
    return min;
  }
  const double share = (x - first) / (last - first);
  const double value = std::floor(D(min) + share * (D(max) - D(min)) + 0.5);
  return static_cast<int>(std::clamp(value, D(min), D(max)));
}

double SliderKnobPlace(int value, double width, int min, int max) {
  const double first = SliderFirst();
  const double last = SliderLast(width);
  if (max <= min) {
    return first;
  }
  const int held = std::clamp(value, min, max);
  const double share = (D(held) - D(min)) / (D(max) - D(min));
  return first + share * (last - first);
}

std::optional<int> SliderKeyValue(std::uint32_t keysym, int value, int min,
                                  int max) {
  switch (keysym) {
    case keysym::kLeft:
    case keysym::kDown:
      return std::clamp(value - 1, min, max);
    case keysym::kRight:
    case keysym::kUp:
      return std::clamp(value + 1, min, max);
    case keysym::kHome:
      return min;
    case keysym::kEnd:
      return max;
    default:
      return std::nullopt;
  }
}

}  // namespace solibre::display
