#include "window_record.h"

#include <algorithm>
#include <cstddef>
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
constexpr unsigned char kC1Lead = 0xc2;
constexpr unsigned char kC1First = 0x80;
constexpr unsigned char kC1Last = 0x9f;

// `\x` and the two lowercase hex digits of a byte.
std::string HexEscape(unsigned char byte) {
  constexpr std::string_view kDigits = "0123456789abcdef";
  return {'\\', 'x', kDigits[byte / kHexBase], kDigits[byte % kHexBase]};
}

// Whether the two bytes at `at` are a UTF-8 C1 control, U+0080 to U+009F,
// which a terminal takes for a command as it does a byte below 0x20.
bool IsC1(std::string_view text, std::size_t at) {
  return at + 1 < text.size() &&
         static_cast<unsigned char>(text[at]) == kC1Lead &&
         static_cast<unsigned char>(text[at + 1]) >= kC1First &&
         static_cast<unsigned char>(text[at + 1]) <= kC1Last;
}

// Each byte below 0x20, and 0x7f, and each C1 control, as `\x` and two
// lowercase hex digits for each of its bytes, as gui-toolchain escapes what a
// terminal could take for commands.
std::string Escaped(std::string_view text) {
  std::string escaped;
  for (std::size_t at = 0; at < text.size(); ++at) {
    const auto byte = static_cast<unsigned char>(text[at]);
    if (IsC1(text, at)) {
      escaped += HexEscape(byte);
      escaped += HexEscape(static_cast<unsigned char>(text[++at]));
    } else if (byte < kFirstPrintable || byte == kDelete) {
      escaped += HexEscape(byte);
    } else {
      escaped += text[at];
    }
  }
  return escaped;
}

std::string Pixels(int units, double scale) {
  return std::to_string(DevicePixels(units, scale));
}

}  // namespace

std::string WindowRecord::Text(const WindowStack &stack, const PidOf &pid_of,
                               double scale,
                               const WindowPredicate &not_responding) {
  std::string text;
  for (const Window &window : stack.BottomToTop()) {
    if (window.kind != WindowKind::kNormal) {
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
