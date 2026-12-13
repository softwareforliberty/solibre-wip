// libinput's scroll amounts as the core's `Scroll` events (R37): rounded to
// the nearest whole value and held in `i32`, so no amount is out of the range
// the worker interface's fields take. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SCROLL_INPUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SCROLL_INPUT_H_

#include <cstdint>

#include "input_events.h"

namespace solibre::display {

/// `value` rounded to the nearest integer, halves away from zero, and held
/// from the lowest `i32` to the highest; `nan` is 0.
[[nodiscard]] std::int32_t RoundedToI32(double value);

/// A wheel's event: each axis in 120ths of a notch, as libinput's `v120`.
[[nodiscard]] Scroll WheelScroll(double dx, double dy);

/// A finger's or a continuous source's event: each axis in logical units
/// (libinput's amount), turned into points. A finger whose axes both read 0
/// has lifted, which is the `stop`; a continuous source never stops.
[[nodiscard]] Scroll PointScroll(ScrollSource source, double dx, double dy);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SCROLL_INPUT_H_
