#include "lines.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "values.h"

namespace solibre::gui_check {
namespace {

constexpr std::string_view kEventPrefix = "event";

bool IsDigit(char character) {
  return std::isdigit(static_cast<unsigned char>(character)) != 0;
}

// `text` with each byte below 0x20, and 0x7f, written as \x and two lowercase
// hex digits, so a name or a message cannot drive the terminal.
std::string Escaped(std::string_view text) {
  constexpr std::string_view kHex = "0123456789abcdef";
  constexpr unsigned char kFirstPrintable = 0x20;
  constexpr unsigned char kDelete = 0x7f;
  constexpr unsigned kNibbleBits = 4;
  constexpr unsigned kNibbleMask = 0xf;
  std::string escaped;
  for (const char character : text) {
    const auto byte = static_cast<unsigned char>(character);
    if (byte >= kFirstPrintable && byte != kDelete) {
      escaped += character;
      continue;
    }
    escaped += "\\x";
    escaped += kHex[byte >> kNibbleBits];
    escaped += kHex[byte & kNibbleMask];
  }
  return escaped;
}

// The digits of an event device's number without their leading zeros, or
// nothing for any other sysname.
std::optional<std::string_view> DigitsOf(std::string_view sysname) {
  if (!IsEventDevice(sysname)) {
    return std::nullopt;
  }
  std::string_view digits = sysname.substr(kEventPrefix.size());
  while (digits.size() > 1 && digits.front() == '0') {
    digits.remove_prefix(1);
  }
  return digits;
}

// Numbers compared as digit strings, so no length overflows.
bool NumberLess(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return left.size() < right.size();
  }
  return left < right;
}

bool DeviceLess(const InputDevice &left, const InputDevice &right) {
  const auto left_digits = DigitsOf(left.sysname);
  const auto right_digits = DigitsOf(right.sysname);
  if (left_digits.has_value() != right_digits.has_value()) {
    return left_digits.has_value();
  }
  if (left_digits && *left_digits != *right_digits) {
    return NumberLess(*left_digits, *right_digits);
  }
  return left.sysname < right.sysname;
}

}  // namespace

std::string DeviceLine(const InputDevice &device) {
  const std::array<std::pair<bool, std::string_view>, 7> capabilities = {{
      {device.keyboard, "keyboard"},
      {device.pointer, "pointer"},
      {device.touch, "touch"},
      {device.tablet_tool, "tablet-tool"},
      {device.tablet_pad, "tablet-pad"},
      {device.gesture, "gesture"},
      {device.switch_device, "switch"},
  }};
  std::string joined;
  for (const auto &[present, name] : capabilities) {
    if (!present) {
      continue;
    }
    joined += joined.empty() ? "" : ",";
    joined += name;
  }
  return device.sysname + ": " + Escaped(device.name) + ": " +
         (joined.empty() ? "none" : joined);
}

std::string GlyphLine(const Glyph &glyph) {
  return std::to_string(glyph.id) + " " + std::to_string(glyph.cluster) + " " +
         std::to_string(glyph.x_advance) + " " +
         std::to_string(glyph.y_advance) + " " +
         std::to_string(glyph.x_offset) + " " + std::to_string(glyph.y_offset);
}

std::string CaseLine(std::string_view name, const CaseOutcome &outcome) {
  std::string line = "gui-check: ";
  line += name;
  line += outcome ? ": ok" : ": failed (" + outcome.error() + ")";
  return line;
}

std::string LibinputMessageLine(std::string_view message) {
  if (message.ends_with('\n')) {
    message.remove_suffix(1);
  }
  return "gui-check: libinput: " + Escaped(message);
}

bool IsEventDevice(std::string_view sysname) {
  if (!sysname.starts_with(kEventPrefix)) {
    return false;
  }
  sysname.remove_prefix(kEventPrefix.size());
  return !sysname.empty() && std::ranges::all_of(sysname, IsDigit);
}

void SortByEventNumber(std::vector<InputDevice> &devices) {
  std::ranges::sort(devices, DeviceLess);
}

}  // namespace solibre::gui_check
