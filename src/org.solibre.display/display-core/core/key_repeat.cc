#include "key_repeat.h"

#include <cstdint>
#include <optional>

#include "input_events.h"

namespace solibre::display {

void KeyRepeat::Press(std::uint32_t keycode, bool repeats,
                      const KeyPress &press, Millis now) {
  if (!repeats) {
    keycode_.reset();
    return;
  }
  keycode_ = keycode;
  press_ = press;
  next_ = now + kDelay;
}

void KeyRepeat::Release(std::uint32_t keycode) {
  if (keycode_ == keycode) {
    keycode_.reset();
  }
}

void KeyRepeat::FocusLost() { keycode_.reset(); }

std::optional<KeyPress> KeyRepeat::OnTime(Millis now) {
  if (!keycode_ || now < next_) {
    return std::nullopt;
  }
  // A repeat that came late is not made up for by a burst.
  next_ = next_ + kInterval > now ? next_ + kInterval : now + kInterval;
  return press_;
}

std::optional<KeyRepeat::Millis> KeyRepeat::Deadline() const {
  if (!keycode_) {
    return std::nullopt;
  }
  return next_;
}

}  // namespace solibre::display
