// A slider's track: the value under a place, the value a key makes and the
// place of the knob (image-editor R4). Lengths are units from the slider's
// left edge. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SLIDER_TRACK_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SLIDER_TRACK_H_

#include <cstdint>
#include <optional>

namespace solibre::display {

/// The knob's radius, in units: it is 16 across.
inline constexpr double kSliderKnobRadius = 8;

/// The place of the knob's center at `min`: the knob's radius from the left.
[[nodiscard]] double SliderFirst();

/// The place of the knob's center at `max` in a slider `width` units across,
/// which is the first place when the slider is no wider than the knob.
[[nodiscard]] double SliderLast(double width);

/// The value under the place `x`: round(`min` + (`x` - a) / (b - a) *
/// (`max` - `min`)), halves up, clamped to `min` to `max`, where a and b are
/// the knob center's first and last places. `min` when a and b are the same.
[[nodiscard]] int SliderValueAt(double x, double width, int min, int max);

/// The place of the knob's center for `value`, clamped to `min` to `max`.
[[nodiscard]] double SliderKnobPlace(int value, double width, int min,
                                     int max);

/// The value a key makes of `value`: Left and Down lower it by 1, Right and Up
/// raise it by 1, Home sets `min` and End sets `max`, each clamped; nothing for
/// any other key.
[[nodiscard]] std::optional<int> SliderKeyValue(std::uint32_t keysym,
                                                int value, int min, int max);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SLIDER_TRACK_H_
