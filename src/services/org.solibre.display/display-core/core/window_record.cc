#include "window_record.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>

#include "drawing/geometry.h"
#include "messages.h"
#include "windows.h"

namespace solibre::display {

namespace {

std::string Pixels(int units, double scale) {
  return std::to_string(DevicePixels(units, scale));
}

}  // namespace

std::string WindowRecord::Text(const WindowStack &stack, const PidOf &pid_of,
                               double scale,
                               const WindowPredicate &not_responding) {
  std::string text;
  // A window the record names is one a person sees: a panel window of another
  // app, hidden, is not (R71).
  for (const Window &window : stack.Visible()) {
    if (!HasFrame(window)) {
      continue;
    }
    text += std::to_string(pid_of(window));
    text += ' ' + std::to_string(window.key.id);
    text += ' ' + Pixels(window.content.x, scale);
    text += ' ' + Pixels(window.content.y, scale);
    text += ' ' + Pixels(window.content.width, scale);
    text += ' ' + Pixels(window.content.height, scale);
    text += stack.Focused() == window.key ? " 1" : " 0";
    if (window.unresponsive) {
      text += " unresponsive ";
    } else {
      text += not_responding && not_responding(window) ? " not-responding "
                                                       : " ok ";
    }
    text += std::to_string(window.input_count) + ' ';
    text += std::to_string(window.settled_count) + ' ';
    text += EscapedText(window.title) + '\n';
  }
  return text;
}

void WindowRecord::Attempted(Millis now, bool written) {
  last_attempt_ = now;
  if (written) {
    pending_ = false;
  }
}

std::optional<WindowRecord::Millis> WindowRecord::NextWrite(Millis now) const {
  if (!pending_) {
    return std::nullopt;
  }
  if (!last_attempt_) {
    return now;
  }
  return std::max(now, *last_attempt_ + kWriteInterval);
}

}  // namespace solibre::display
