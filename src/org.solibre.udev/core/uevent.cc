// Parses uevent files and kernel messages, and finds a property.
#include "uevent.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "ports.h"

namespace solibre::udev {
namespace {

// The kernel's netlink port id.
constexpr std::uint32_t kKernelPort = 0;

// Splits `text` at `separator` and gives each piece that holds a `=` after a
// non-empty key as a property.
Properties ParseSeparated(std::string_view text, char separator) {
  Properties properties;
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find(separator, start);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    const std::string_view piece = text.substr(start, end - start);
    const std::size_t equals = piece.find('=');
    if (equals != std::string_view::npos && equals > 0) {
      properties.push_back({.name = std::string(piece.substr(0, equals)),
                            .value = std::string(piece.substr(equals + 1))});
    }
    start = end + 1;
  }
  return properties;
}

// The value of the property called `name`, empty when there is none.
std::string ValueOf(const Properties &properties, std::string_view name) {
  return std::string(FindProperty(properties, name).value_or(""));
}

}  // namespace

std::optional<std::string_view> FindProperty(const Properties &properties,
                                             std::string_view name) {
  const auto found = std::ranges::find(properties, name, &Property::name);
  if (found == properties.end()) {
    return std::nullopt;
  }
  return found->value;
}

Properties ParseUeventFile(std::string_view text) {
  return ParseSeparated(text, '\n');
}

std::optional<Uevent> AcceptUevent(const Datagram &datagram) {
  if (datagram.sender != kKernelPort || datagram.truncated) {
    return std::nullopt;
  }
  Uevent event;
  event.properties = ParseSeparated(datagram.bytes, '\0');
  event.action = ValueOf(event.properties, "ACTION");
  event.devpath = ValueOf(event.properties, "DEVPATH");
  event.subsystem = ValueOf(event.properties, "SUBSYSTEM");
  if (event.action.empty() || event.devpath.empty() ||
      event.subsystem.empty()) {
    return std::nullopt;
  }
  return event;
}

}  // namespace solibre::udev
