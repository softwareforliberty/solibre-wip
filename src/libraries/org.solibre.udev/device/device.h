// Devices read from sysfs (R18 to R21, R25).
#ifndef SOLIBRE_UDEV_DEVICE_DEVICE_H_
#define SOLIBRE_UDEV_DEVICE_DEVICE_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "core/uevent.h"
#include "device/context.h"

namespace solibre::udev {

/// A device: a value holding what libudev reports about it.
struct Device {
  /// The sysfs root and the path beneath it: `<root>/devices/...`.
  std::string syspath;
  std::string sysname;
  std::string subsystem;
  std::string devtype;
  std::uint64_t devnum = 0;
  std::optional<std::string> devnode;
  std::string action;
  Properties properties;
};

/// Reads the device at `path` (R18): a syspath under the sysfs root or its
/// `/sys/` alias. Fails with `EINVAL` for a path outside the root, `ENODEV`
/// for a path that is not a folder with a `uevent` file under `devices/`, or
/// the errno of a read, such as `EACCES`.
[[nodiscard]] std::expected<Device, int> LoadDevice(const Context &context,
                                                    std::string_view path);

/// Reads the character device (`type` 'c') or block device (`type` 'b') with
/// the number `devnum`. Fails with `EINVAL` for any other type and `ENODEV`
/// when no device has the number.
[[nodiscard]] std::expected<Device, int> LoadDeviceByDevnum(
    const Context &context, char type, std::uint64_t devnum);

/// Reads the nearest ancestor of `device` that is a device. Fails with
/// `ENOENT` when there is none.
[[nodiscard]] std::expected<Device, int> LoadParent(const Context &context,
                                                    const Device &device);

/// Reads the sysfs file `attribute` of `device`, without its trailing
/// newlines. A link gives the last component of its target. Fails with the
/// errno of the read, `EACCES` for a file the caller may not read (R25).
[[nodiscard]] std::expected<std::string, int> ReadSysattr(
    const Context &context, const Device &device, std::string_view attribute);

/// Builds the device a kernel event describes (R23): its fields from the
/// event, its properties as R20 gives them, and R21's worked out now unless
/// the event is a removal or the device's capabilities cannot be read.
[[nodiscard]] Device DeviceFromEvent(const Context &context,
                                     const Uevent &event);

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_DEVICE_DEVICE_H_
