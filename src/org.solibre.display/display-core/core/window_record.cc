#include "window_record.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "drawing/geometry.h"
#include "windows.h"

namespace solibre::display {

namespace {

constexpr unsigned char kFirstPrintable = 0x20;
constexpr unsigned char kDelete = 0x7f;
constexpr unsigned kHexBase = 16;

// `\x` and the two lowercase hex digits of a byte.
std::string HexEscape(unsigned char byte) {
  constexpr std::string_view kDigits = "0123456789abcdef";
  return {'\\', 'x', kDigits[byte / kHexBase], kDigits[byte % kHexBase]};
}

// Each byte below 0x20, and 0x7f, as `\x` and two lowercase hex digits, as
// gui-toolchain escapes what a terminal could take for commands.
std::string Escaped(std::string_view text) {
  std::string escaped;
  for (const char character : text) {
    const auto byte = static_cast<unsigned char>(character);
    if (byte < kFirstPrintable || byte == kDelete) {
      escaped += HexEscape(byte);
    } else {
      escaped += character;
    }
  }
  return escaped;
}

std::string Pixels(int units, double scale) {
  return std::to_string(DevicePixels(units, scale));
}

}  // namespace

std::string WindowRecord::Text(const WindowStack &stack, const PidOf &pid_of,
                               double scale) {
  std::string text;
  for (const Window &window : stack.BottomToTop()) {
    text += std::to_string(pid_of(window.worker));
    text += ' ' + std::to_string(window.key.id);
    text += ' ' + Pixels(window.content.x, scale);
    text += ' ' + Pixels(window.content.y, scale);
    text += ' ' + Pixels(window.content.width, scale);
    text += ' ' + Pixels(window.content.height, scale);
    text += stack.Focused() == window.key ? " 1" : " 0";
    text += window.unresponsive ? " unresponsive " : " ok ";
    text += Escaped(window.title) + '\n';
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
