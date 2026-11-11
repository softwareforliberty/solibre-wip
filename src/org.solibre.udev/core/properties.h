// A device's devnode, property list and device number (R19, R20).
#ifndef SOLIBRE_UDEV_CORE_PROPERTIES_H_
#define SOLIBRE_UDEV_CORE_PROPERTIES_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "uevent.h"

namespace solibre::udev {

/// Gives the devnode (R19): `devices_root`, a `/`, then the `DEVNAME` of
/// `uevent`. A device with no `DEVNAME`, or an empty one, has none.
[[nodiscard]] std::optional<std::string> Devnode(const Properties &uevent,
                                                 std::string_view devices_root);

/// Gives a device's properties (R20): the pairs of `uevent` in order, with the
/// first `DEVNAME` holding the devnode, then `DEVPATH` and `SUBSYSTEM` when
/// `uevent` lacks them, then `extra`, R21's.
[[nodiscard]] Properties DeviceProperties(const Properties &uevent,
                                          std::string_view devpath,
                                          std::string_view subsystem,
                                          std::string_view devices_root,
                                          const Properties &extra);

/// The device number the `MAJOR` and `MINOR` of `uevent` make, in the layout
/// of the C library's `makedev`, or 0 when either is missing or unreadable.
[[nodiscard]] std::uint64_t Devnum(const Properties &uevent);

/// The two halves of a device number.
struct MajorMinor {
  std::uint32_t major;
  std::uint32_t minor;
};

/// Splits a device number made by `Devnum`; the C library's `major` and
/// `minor` in one call, so the layers above never spell the layout.
[[nodiscard]] MajorMinor SplitDevnum(std::uint64_t devnum);

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_CORE_PROPERTIES_H_
