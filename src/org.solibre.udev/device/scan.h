// Enumerating devices (R22).
#ifndef SOLIBRE_UDEV_DEVICE_SCAN_H_
#define SOLIBRE_UDEV_DEVICE_SCAN_H_

#include <expected>
#include <string>
#include <vector>

#include "core/match.h"
#include "device/context.h"

namespace solibre::udev {

/// Walks `devices/` and gives the syspath of each device (a folder holding a
/// `uevent` file) that `filter` matches, in syspath order. A link is not
/// followed, so no device is given twice. A folder that cannot be read, or
/// a device that disappears during the walk, is left out. Fails with the
/// errno of reading `devices/` itself.
[[nodiscard]] std::expected<std::vector<std::string>, int> ScanDevices(
    const Context &context, const DeviceFilter &filter);

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_DEVICE_SCAN_H_
