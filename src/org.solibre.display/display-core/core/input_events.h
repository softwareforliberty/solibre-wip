// What the input libraries tell the session, as plain values.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_INPUT_EVENTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_INPUT_EVENTS_H_

#include <string>
#include <variant>

namespace solibre::display {

/// A key press: the UTF-8 text xkbcommon gives for it, which may be empty,
/// and whether the key is BackSpace.
struct KeyPress {
  std::string text;
  bool backspace = false;
};

struct KeyRelease {};

/// Relative motion by libinput's accelerated delta, in pixels.
struct PointerMotion {
  double dx = 0;
  double dy = 0;
};

/// Absolute motion, each coordinate from 0 to 1 over the device's range.
struct PointerAbsolute {
  double x = 0;
  double y = 0;
};

struct PointerButton {
  bool left = false;
  bool pressed = false;
};

using InputEvent = std::variant<KeyPress, KeyRelease, PointerMotion,
                                PointerAbsolute, PointerButton>;

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_INPUT_EVENTS_H_
