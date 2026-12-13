// Lists and watches input devices through our libudev.
#include "udev_probe.h"

#include <libudev.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/lines.h"
#include "core/report.h"
#include "core/values.h"
#include "sys/deadline.h"
#include "sys/readiness.h"

namespace solibre::gui_check {
namespace {

struct UdevDeleter {
  void operator()(udev *context) const { udev_unref(context); }
};
struct DeviceDeleter {
  void operator()(udev_device *device) const { udev_device_unref(device); }
};
struct EnumerateDeleter {
  void operator()(udev_enumerate *list) const { udev_enumerate_unref(list); }
};
struct MonitorDeleter {
  void operator()(udev_monitor *monitor) const { udev_monitor_unref(monitor); }
};

using UniqueUdev = std::unique_ptr<udev, UdevDeleter>;
using UniqueDevice = std::unique_ptr<udev_device, DeviceDeleter>;
using UniqueEnumerate = std::unique_ptr<udev_enumerate, EnumerateDeleter>;
using UniqueMonitor = std::unique_ptr<udev_monitor, MonitorDeleter>;

constexpr std::string_view kInputProperty = "ID_INPUT";

// libudev's strings may be null.
std::string_view Text(const char *text) {
  return text != nullptr ? std::string_view(text) : std::string_view();
}

// Writes the whole line and a newline to the report pipe.
bool Send(int report_fd, const std::string &line) {
  const std::string text = line + "\n";
  std::string_view remaining = text;
  while (!remaining.empty()) {
    const auto written = ::write(report_fd, remaining.data(), remaining.size());
    if (written < 0 && errno == EINTR) {
      continue;
    }
    if (written <= 0) {
      return false;
    }
    remaining.remove_prefix(static_cast<std::size_t>(written));
  }
  return true;
}

ListedDevice Describe(udev_device *device) {
  ListedDevice listed{
      .devnode = std::string(Text(udev_device_get_devnode(device))),
      .properties = {}};
  udev_list_entry *entry = nullptr;
  udev_list_entry_foreach(entry,
                          udev_device_get_properties_list_entry(device)) {
    const std::string_view name = Text(udev_list_entry_get_name(entry));
    if (name.starts_with(kInputProperty)) {
      listed.properties.push_back(
          std::string(name) + "=" +
          std::string(Text(udev_list_entry_get_value(entry))));
    }
  }
  return listed;
}

// What the watcher has done: the pipe it reports on, the syspath of the first
// event device it saw added, and whether it has seen that one removed.
struct Watch {
  int report_fd;
  std::string added;
  bool done = false;
};

// Reports an event the watcher saw, if it is the add of the first event device
// or the remove of that one. Gives false when a line can't be sent.
bool Report(Watch &watch, udev_device *device) {
  const std::string_view action = Text(udev_device_get_action(device));
  const std::string syspath(Text(udev_device_get_syspath(device)));
  if (action == "add" && watch.added.empty()) {
    watch.added = syspath;
    udev_device *parent = udev_device_get_parent(device);
    const std::string_view name =
        parent != nullptr ? Text(udev_device_get_sysattr_value(parent, "name"))
                          : std::string_view("?");
    const std::string_view keyboard =
        Text(udev_device_get_property_value(device, "ID_INPUT_KEYBOARD"));
    return Send(watch.report_fd, FormatAdd(syspath, keyboard == "1", name));
  }
  if (action == "remove" && syspath == watch.added) {
    watch.done = true;
    return Send(watch.report_fd, FormatRemove(syspath));
  }
  return true;
}

// Makes a monitor of input events with receiving enabled, and tells the parent
// it is receiving. Gives null when any step fails.
UniqueMonitor StartMonitor(udev *context, int report_fd) {
  UniqueMonitor monitor(udev_monitor_new_from_netlink(context, "udev"));
  if (!monitor ||
      udev_monitor_filter_add_match_subsystem_devtype(monitor.get(), "input",
                                                      nullptr) != 0 ||
      udev_monitor_enable_receiving(monitor.get()) != 0 ||
      !Send(report_fd, FormatReceiving())) {
    return nullptr;
  }
  return monitor;
}

}  // namespace

std::expected<std::vector<ListedDevice>, std::string> ListEventDevices() {
  const UniqueUdev context(udev_new());
  if (!context) {
    return std::unexpected("udev_new failed");
  }
  const UniqueEnumerate list(udev_enumerate_new(context.get()));
  if (!list || udev_enumerate_add_match_subsystem(list.get(), "input") != 0 ||
      udev_enumerate_add_match_sysname(list.get(), "event*") != 0 ||
      udev_enumerate_scan_devices(list.get()) != 0) {
    return std::unexpected("cannot enumerate input devices");
  }
  std::vector<ListedDevice> devices;
  udev_list_entry *entry = nullptr;
  udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(list.get())) {
    const UniqueDevice device(udev_device_new_from_syspath(
        context.get(), udev_list_entry_get_name(entry)));
    if (device && IsEventDevice(Text(udev_device_get_sysname(device.get())))) {
      devices.push_back(Describe(device.get()));
    }
  }
  return devices;
}

int ReportEventDevices(int report_fd) {
  const auto devices = ListEventDevices();
  if (!devices) {
    return 1;
  }
  for (const ListedDevice &device : *devices) {
    if (!Send(report_fd, FormatListedDevice(device))) {
      return 1;
    }
  }
  return 0;
}

int WatchInputHotplug(int report_fd) {
  const UniqueUdev context(udev_new());
  if (!context) {
    return 1;
  }
  const UniqueMonitor monitor = StartMonitor(context.get(), report_fd);
  if (!monitor) {
    return 1;
  }
  Watch watch{.report_fd = report_fd, .added = {}};
  Deadline deadline = Deadline::FromNow();
  while (!watch.done) {
    if (!WaitReadable(udev_monitor_get_fd(monitor.get()), deadline)) {
      return 1;
    }
    const UniqueDevice device(udev_monitor_receive_device(monitor.get()));
    if (!device ||
        !IsEventDevice(Text(udev_device_get_sysname(device.get())))) {
      continue;
    }
    if (!Report(watch, device.get())) {
      return 1;
    }
    deadline = Deadline::FromNow();
  }
  return 0;
}

}  // namespace solibre::gui_check
