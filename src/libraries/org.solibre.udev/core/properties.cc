// A device's properties: the uevent file, the paths and the devnode.
#include "properties.h"

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "uevent.h"

namespace solibre::udev {
namespace {

// The layout of a device number, as the C library's `makedev` makes one: the
// major's low 12 bits at bit 8 and the rest at bit 32; the minor's low 8 bits
// at bit 0 and the rest at bit 12.
constexpr std::uint64_t kMajorLowMask = 0xfffU;
constexpr std::uint64_t kMajorHighMask = 0xfffff000U;
constexpr std::uint64_t kMinorLowMask = 0xffU;
constexpr std::uint64_t kMinorHighMask = 0xffffff00U;
constexpr unsigned kMajorLowShift = 8;
constexpr unsigned kMajorHighShift = 32;
constexpr unsigned kMinorHighShift = 12;

// Reads a whole decimal number, or gives `nullopt`.
std::optional<std::uint64_t> ParseNumber(std::optional<std::string_view> text) {
  if (!text) {
    return std::nullopt;
  }
  std::uint64_t number = 0;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const char *end = text->data() + text->size();
  const auto [stop, error] = std::from_chars(text->data(), end, number);
  if (error != std::errc() || stop != end) {
    return std::nullopt;
  }
  return number;
}

// Adds a property unless one of that name is there already.
void AddIfAbsent(Properties &properties, std::string_view name,
                 std::string_view value) {
  if (!FindProperty(properties, name)) {
    properties.push_back(
        {.name = std::string(name), .value = std::string(value)});
  }
}

}  // namespace

std::optional<std::string> Devnode(const Properties &uevent,
                                   std::string_view devices_root) {
  const auto name = FindProperty(uevent, "DEVNAME");
  if (!name || name->empty()) {
    return std::nullopt;
  }
  std::string node(devices_root);
  node += '/';
  node += *name;
  return node;
}

Properties DeviceProperties(const Properties &uevent, std::string_view devpath,
                            std::string_view subsystem,
                            std::string_view devices_root,
                            const Properties &extra) {
  Properties properties = uevent;
  if (auto node = Devnode(uevent, devices_root)) {
    for (Property &property : properties) {
      if (property.name == "DEVNAME") {
        property.value = std::move(*node);
        break;
      }
    }
  }
  AddIfAbsent(properties, "DEVPATH", devpath);
  AddIfAbsent(properties, "SUBSYSTEM", subsystem);
  properties.insert(properties.end(), extra.begin(), extra.end());
  return properties;
}

std::uint64_t Devnum(const Properties &uevent) {
  const auto major = ParseNumber(FindProperty(uevent, "MAJOR"));
  const auto minor = ParseNumber(FindProperty(uevent, "MINOR"));
  if (!major || !minor) {
    return 0;
  }
  return ((*major & kMajorHighMask) << kMajorHighShift) |
         ((*major & kMajorLowMask) << kMajorLowShift) |
         ((*minor & kMinorHighMask) << kMinorHighShift) |
         (*minor & kMinorLowMask);
}

MajorMinor SplitDevnum(std::uint64_t devnum) {
  const std::uint64_t major = ((devnum >> kMajorLowShift) & kMajorLowMask) |
                              ((devnum >> kMajorHighShift) & kMajorHighMask);
  const std::uint64_t minor =
      (devnum & kMinorLowMask) | ((devnum >> kMinorHighShift) & kMinorHighMask);
  return {.major = static_cast<std::uint32_t>(major),
          .minor = static_cast<std::uint32_t>(minor)};
}

}  // namespace solibre::udev
