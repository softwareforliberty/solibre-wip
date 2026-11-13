#include "devices.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <string_view>
#include <vector>

namespace solibre::display {

namespace {

constexpr std::string_view kScreenSubsystem = "drm";
constexpr std::string_view kScreenPrefix = "card";
constexpr std::string_view kEventSubsystem = "input";
constexpr std::string_view kEventPrefix = "event";
constexpr unsigned kBase = 10;

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// Whether the name is the prefix and at least one digit, and nothing else.
bool IsPrefixAndDigits(std::string_view name, std::string_view prefix) {
  if (!name.starts_with(prefix)) {
    return false;
  }
  name.remove_prefix(prefix.size());
  return !name.empty() && std::ranges::all_of(name, IsDigit);
}

}  // namespace

bool IsScreenDevice(std::string_view subsystem, std::string_view sysname) {
  return subsystem == kScreenSubsystem &&
         IsPrefixAndDigits(sysname, kScreenPrefix);
}

bool IsEventDevice(std::string_view subsystem, std::string_view sysname) {
  return subsystem == kEventSubsystem &&
         IsPrefixAndDigits(sysname, kEventPrefix);
}

std::optional<unsigned> ScreenNumber(std::string_view sysname) {
  if (!IsPrefixAndDigits(sysname, kScreenPrefix)) {
    return std::nullopt;
  }
  constexpr unsigned kLargest = std::numeric_limits<unsigned>::max();
  unsigned number = 0;
  for (const char digit : sysname.substr(kScreenPrefix.size())) {
    const auto value = static_cast<unsigned>(digit - '0');
    if (number > (kLargest - value) / kBase) {
      return kLargest;
    }
    number = number * kBase + value;
  }
  return number;
}

std::vector<ScreenDevice> OrderScreens(std::vector<ScreenDevice> screens) {
  std::erase_if(screens, [](const ScreenDevice &screen) {
    return !ScreenNumber(screen.sysname).has_value();
  });
  std::ranges::stable_sort(
      screens, [](const ScreenDevice &left, const ScreenDevice &right) {
        return ScreenNumber(left.sysname) < ScreenNumber(right.sysname);
      });
  return screens;
}

}  // namespace solibre::display
