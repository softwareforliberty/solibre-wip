#include "caret_blink.h"

#include <algorithm>
#include <cstdint>
#include <optional>

namespace solibre::display {

void CaretBlink::TakeFocus(std::int64_t now) {
  focus_time_ = now;
  event_time_ = now;
}

void CaretBlink::Touch(std::int64_t now) {
  event_time_ = std::max(event_time_, now);
}

bool CaretBlink::Shown(std::int64_t now, bool focused) const {
  if (!focused) {
    return false;
  }
  if (now >= event_time_ + kCaretSettles) {
    return true;
  }
  return std::max<std::int64_t>(now - focus_time_, 0) % (2 * kCaretHalfPeriod) <
         kCaretHalfPeriod;
}

std::optional<std::int64_t> CaretBlink::NextChange(std::int64_t now,
                                                   bool focused) const {
  const std::int64_t settles = event_time_ + kCaretSettles;
  if (!focused || now >= settles) {
    return std::nullopt;
  }
  const std::int64_t since = std::max<std::int64_t>(now - focus_time_, 0);
  const std::int64_t toggle =
      focus_time_ + (since / kCaretHalfPeriod + 1) * kCaretHalfPeriod;
  return std::min(toggle, settles);
}

}  // namespace solibre::display
