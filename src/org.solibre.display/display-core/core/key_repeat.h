// Key repeat (R36): a key the keymap marks as repeating, held 500 ms, repeats
// every 33 ms until its release, another key's press or the loss of keyboard
// focus. It keeps the one key that repeats and the time of its next repeat.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_KEY_REPEAT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_KEY_REPEAT_H_

#include <cstdint>
#include <optional>

#include "input_events.h"

namespace solibre::display {

class KeyRepeat {
 public:
  using Millis = std::int64_t;

  /// How long a key is held before it repeats, and the time between repeats:
  /// GNOME's defaults.
  static constexpr Millis kDelay = 500;
  static constexpr Millis kInterval = 33;

  /// A key press of the evdev `keycode` at `now`: any key that repeated stops,
  /// and this one starts to if the keymap says it `repeats`.
  void Press(std::uint32_t keycode, bool repeats, const KeyPress &press,
             Millis now);

  /// The key of `keycode` was released: it stops if it is the one repeating.
  void Release(std::uint32_t keycode);

  /// The window lost keyboard focus: the repeat stops.
  void FocusLost();

  /// The press to send again, if the repeat's time has come at `now`.
  [[nodiscard]] std::optional<KeyPress> OnTime(Millis now);

  /// When the repeat is next due, while a key repeats.
  [[nodiscard]] std::optional<Millis> Deadline() const;

 private:
  std::optional<std::uint32_t> keycode_;
  KeyPress press_;
  Millis next_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_KEY_REPEAT_H_
