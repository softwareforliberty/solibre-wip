// What the input libraries tell the session, as plain values.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_INPUT_EVENTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_INPUT_EVENTS_H_

#include <cstdint>
#include <string>
#include <variant>

namespace solibre::display {

/// The keysym xkbcommon gives BackSpace.
inline constexpr std::uint32_t kKeysymBackSpace = 0xFF08;

/// A key press: the UTF-8 text xkbcommon gives for it, which may be empty,
/// its keysym, the evdev code of the key, and whether the keymap marks the
/// key as repeating (R36). `level1` and `level2` are the keysyms the key has
/// at levels 1 and 2 of the layout a shortcut matches in (R29), since
/// `keysym` has Shift applied; 0 when the key has none.
struct KeyPress {
  std::string text;
  std::uint32_t keysym = 0;
  std::uint32_t keycode = 0;
  bool repeats = false;
  std::uint32_t level1 = 0;
  std::uint32_t level2 = 0;
};

/// A key release, with the keysym the key had and the evdev code of the key.
struct KeyRelease {
  std::uint32_t keysym = 0;
  std::uint32_t keycode = 0;
};

/// Relative motion by libinput's accelerated delta, in pixels. `time_us` is
/// the input event's own time in microseconds (desktop R55); 0 for none.
struct PointerMotion {
  double dx = 0;
  double dy = 0;
  std::uint64_t time_us = 0;
};

/// Absolute motion, each coordinate from 0 to 1 over the device's range.
struct PointerAbsolute {
  double x = 0;
  double y = 0;
  std::uint64_t time_us = 0;
};

/// The buttons the core tells apart; any other is `kOther` (R38 ignores it).
enum class Button { kLeft, kRight, kMiddle, kOther };

struct PointerButton {
  Button button = Button::kOther;
  bool pressed = false;
  std::uint64_t time_us = 0;
};

/// Where a scroll event came from (R37).
enum class ScrollSource { kWheel, kFinger, kContinuous };

/// A scroll event. A wheel's `dx` and `dy` are in 120ths of a notch; a
/// finger's and a continuous source's are in points (1/256 logical unit).
/// `stop` is a finger's lift. Each amount is rounded and held in `i32`.
struct Scroll {
  ScrollSource source = ScrollSource::kWheel;
  std::int32_t dx = 0;
  std::int32_t dy = 0;
  bool stop = false;
};

using InputEvent = std::variant<KeyPress, KeyRelease, PointerMotion,
                                PointerAbsolute, PointerButton, Scroll>;

/// The time of a pointer event as the input library gave it, in
/// microseconds; 0 for any other event (desktop R55).
[[nodiscard]] inline std::uint64_t InputTime(const InputEvent &event) {
  if (const auto *motion = std::get_if<PointerMotion>(&event)) {
    return motion->time_us;
  }
  if (const auto *absolute = std::get_if<PointerAbsolute>(&event)) {
    return absolute->time_us;
  }
  if (const auto *button = std::get_if<PointerButton>(&event)) {
    return button->time_us;
  }
  return 0;
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_INPUT_EVENTS_H_
