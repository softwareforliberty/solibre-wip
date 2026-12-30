// The udev_monitor functions. The monitor owns its event source; one made
// by `udev_monitor_new_from_netlink` reads the kernel's uevent socket.
#include <cerrno>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "api/handles.h"
#include "core/ports.h"
#include "device/device.h"
#include "device/monitor.h"
#include "libudev.h"
#include "sys/netlink.h"

namespace {

// The kernel's multicast group of uevents.
constexpr unsigned kKernelGroup = 1;

// The names `udev_monitor_new_from_netlink` takes; both read the kernel's
// events here, as no other process sends any.
bool IsKnownSource(const char *name) {
  return name != nullptr &&
         (std::strcmp(name, "udev") == 0 || std::strcmp(name, "kernel") == 0);
}

}  // namespace

namespace solibre::udev {

udev_monitor *MakeMonitor(::udev *context,
                          std::unique_ptr<UeventSource> source) {
  auto *handle = NewHandle<udev_monitor>();
  handle->context = udev_ref(context);
  handle->monitor = std::make_unique<Monitor>(std::move(source));
  return handle;
}

}  // namespace solibre::udev

extern "C" {
// The signatures are libudev's, which take each handle as non-const.
// NOLINTBEGIN(misc-const-correctness)

struct udev_monitor *udev_monitor_new_from_netlink(struct udev *udev,
                                                   const char *name) {
  if (udev == nullptr || !IsKnownSource(name)) {
    errno = EINVAL;
    return nullptr;
  }
  auto source = solibre::udev::NetlinkSource::Open(kKernelGroup);
  if (!source) {
    errno = source.error();
    return nullptr;
  }
  return solibre::udev::MakeMonitor(
      udev, std::make_unique<solibre::udev::NetlinkSource>(std::move(*source)));
}

// Gives null whether or not it freed the monitor; none can be referenced
// more than once.
struct udev_monitor *udev_monitor_unref(struct udev_monitor *udev_monitor) {
  if (udev_monitor == nullptr) {
    return nullptr;
  }
  udev_unref(udev_monitor->context);
  solibre::udev::DeleteHandle(udev_monitor);
  return nullptr;
}

int udev_monitor_filter_add_match_subsystem_devtype(
    struct udev_monitor *udev_monitor, const char *subsystem,
    const char *devtype) {
  if (udev_monitor == nullptr || subsystem == nullptr) {
    return -EINVAL;
  }
  std::optional<std::string> type;
  if (devtype != nullptr) {
    type = devtype;
  }
  udev_monitor->monitor->AddFilter(subsystem, std::move(type));
  return 0;
}

// The socket is bound when it is made, so there is nothing more to do.
int udev_monitor_enable_receiving(struct udev_monitor *udev_monitor) {
  return udev_monitor == nullptr ? -EINVAL : 0;
}

int udev_monitor_get_fd(struct udev_monitor *udev_monitor) {
  return udev_monitor == nullptr ? -EINVAL : udev_monitor->monitor->Fd();
}

struct udev_device *udev_monitor_receive_device(
    struct udev_monitor *udev_monitor) {
  if (udev_monitor == nullptr) {
    errno = EINVAL;
    return nullptr;
  }
  auto received =
      udev_monitor->monitor->Receive(*udev_monitor->context->context);
  if (!received) {
    errno = received.error();
    return nullptr;
  }
  std::optional<solibre::udev::Device> &device = *received;
  if (!device) {
    errno = EAGAIN;
    return nullptr;
  }
  return solibre::udev::MakeDevice(udev_monitor->context, std::move(*device));
}

// NOLINTEND(misc-const-correctness)
}  // extern "C"
