// The screen devices, from our libudev.
#include "devices/screens.h"

#include <libudev.h>

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "shared/devices.h"

namespace solibre::display {

namespace {

struct UdevDeleter {
  void operator()(udev *context) const { udev_unref(context); }
};
struct EnumerateDeleter {
  void operator()(udev_enumerate *list) const { udev_enumerate_unref(list); }
};
struct DeviceDeleter {
  void operator()(udev_device *device) const { udev_device_unref(device); }
};

std::string_view Text(const char *text) {
  return text != nullptr ? std::string_view(text) : std::string_view();
}

}  // namespace

std::expected<std::vector<ScreenDevice>, std::string> ListScreens() {
  const std::unique_ptr<udev, UdevDeleter> context(udev_new());
  if (!context) {
    return std::unexpected("udev_new failed");
  }
  const std::unique_ptr<udev_enumerate, EnumerateDeleter> list(
      udev_enumerate_new(context.get()));
  if (!list || udev_enumerate_add_match_subsystem(list.get(), "drm") != 0 ||
      udev_enumerate_scan_devices(list.get()) != 0) {
    return std::unexpected("cannot enumerate screens");
  }
  std::vector<ScreenDevice> found;
  udev_list_entry *entry = nullptr;
  udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(list.get())) {
    const std::unique_ptr<udev_device, DeviceDeleter> device(
        udev_device_new_from_syspath(context.get(),
                                     udev_list_entry_get_name(entry)));
    if (!device) {
      continue;
    }
    const std::string_view sysname =
        Text(udev_device_get_sysname(device.get()));
    const std::string_view node = Text(udev_device_get_devnode(device.get()));
    if (IsScreenDevice("drm", sysname) && !node.empty()) {
      found.push_back(
          {.sysname = std::string(sysname), .devnode = std::string(node)});
    }
  }
  return OrderScreens(std::move(found));
}

}  // namespace solibre::display
