// Parses uevent files and kernel uevent datagrams (R20, R24).
#ifndef SOLIBRE_UDEV_CORE_UEVENT_H_
#define SOLIBRE_UDEV_CORE_UEVENT_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ports.h"

namespace solibre::udev {

/// One `KEY=value` pair.
struct Property {
  std::string name;
  std::string value;
};

/// Properties in the order they were read.
using Properties = std::vector<Property>;

/// Gives the value of the first property called `name`, or `nullopt`. The
/// view points into `properties`.
[[nodiscard]] std::optional<std::string_view> FindProperty(
    const Properties &properties, std::string_view name);

/// Parses the `KEY=value` lines of a device's `uevent` file, in order. A line
/// with no `=` or with an empty key is ignored.
[[nodiscard]] Properties ParseUeventFile(std::string_view text);

/// A kernel uevent that passed R24's checks.
struct Uevent {
  std::string action;
  std::string devpath;
  std::string subsystem;
  Properties properties;
};

/// Accepts a datagram as a kernel uevent, or gives `nullopt` (R24) when its
/// sender is not the kernel, it was truncated, or it lacks `ACTION`,
/// `DEVPATH` or `SUBSYSTEM`.
[[nodiscard]] std::optional<Uevent> AcceptUevent(const Datagram &datagram);

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_CORE_UEVENT_H_
