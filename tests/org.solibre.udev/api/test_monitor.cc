// Covers: gui-toolchain R17, R23, R24, R27
//
// The monitor functions, through libudev.h: the names the kernel's monitor
// takes, a real socket with nothing pending, and monitors over a scripted
// source for the filters, the devices received and the references.
#include <cerrno>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "../c_text.h"
#include "../fake_mouse.h"
#include "../fake_tree.h"
#include "../scripted_source.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

namespace fs = std::filesystem;

using solibre::udev::AddMouse;
using solibre::udev::Kernel;
using solibre::udev::MakeContext;
using solibre::udev::MakeMonitor;
using solibre::udev::MouseEvent;
using solibre::udev::Scripted;
using solibre::udev::ScriptedSource;
using solibre::udev::Text;
using solibre::udev::Tree;

// A monitor over the events, which the case releases.
udev_monitor *Monitor(udev *context, std::deque<Scripted> events) {
  return MakeMonitor(context,
                     std::make_unique<ScriptedSource>(std::move(events)));
}

void TestTheKernelsMonitorTakesTheNamesUdevAndKernel(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  for (const char *name : {"udev", "kernel"}) {
    udev_monitor *monitor = udev_monitor_new_from_netlink(context, name);
    CHECK(monitor != nullptr);
    CHECK(udev_monitor_unref(monitor) == nullptr);
  }
  udev_unref(context);
}

void TestAnyOtherNameFailsWithEinval(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  for (const char *name : {"", "Udev", "udevx", "other"}) {
    errno = 0;
    CHECK(udev_monitor_new_from_netlink(context, name) == nullptr);
    CHECK(errno == EINVAL);
  }
  errno = 0;
  CHECK(udev_monitor_new_from_netlink(context, nullptr) == nullptr);
  CHECK(errno == EINVAL);
  errno = 0;
  CHECK(udev_monitor_new_from_netlink(nullptr, "udev") == nullptr);
  CHECK(errno == EINVAL);
  udev_unref(context);
}

void TestARealSocketWithNothingPendingFailsWithEagain(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_monitor *monitor = udev_monitor_new_from_netlink(context, "udev");
  CHECK(udev_monitor_enable_receiving(monitor) == 0);
  CHECK(udev_monitor_get_fd(monitor) >= 0);
  errno = 0;
  CHECK(udev_monitor_receive_device(monitor) == nullptr);
  CHECK(errno == EAGAIN);
  udev_monitor_unref(monitor);
  udev_unref(context);
}

void TestAReceivedEventIsADeviceWithItsActionAndProperties(const Tree &tree) {
  AddMouse(tree);
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_monitor *monitor = Monitor(context, {MouseEvent("add")});
  udev_device *device = udev_monitor_receive_device(monitor);
  CHECK(device != nullptr);
  CHECK(Text(udev_device_get_action(device)) == "add");
  CHECK(Text(udev_device_get_sysname(device)) == "event1");
  CHECK(Text(udev_device_get_property_value(device, "ID_INPUT_MOUSE")) == "1");
  CHECK(udev_device_get_udev(device) == context);
  udev_device_unref(device);
  udev_monitor_unref(monitor);
  udev_unref(context);
}

void TestAnEmptyQueueFailsWithEagainAndAnErrorKeepsItsErrno(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  Scripted failed;
  failed.error = ENOBUFS;
  udev_monitor *monitor = Monitor(context, {failed});
  errno = 0;
  CHECK(udev_monitor_receive_device(monitor) == nullptr);
  CHECK(errno == ENOBUFS);
  errno = 0;
  CHECK(udev_monitor_receive_device(monitor) == nullptr);
  CHECK(errno == EAGAIN);
  udev_monitor_unref(monitor);
  udev_unref(context);
}

void TestTheFiltersChooseTheEventsReceived(const Tree &tree) {
  AddMouse(tree);
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_monitor *monitor = Monitor(
      context, {Kernel({"ACTION=add", "DEVPATH=/devices/a", "SUBSYSTEM=block"}),
                Kernel({"ACTION=bind", "DEVPATH=/devices/b", "SUBSYSTEM=usb",
                        "DEVTYPE=usb_interface"}),
                Kernel({"ACTION=change", "DEVPATH=/devices/c", "SUBSYSTEM=usb",
                        "DEVTYPE=usb_device"}),
                MouseEvent("remove")});
  CHECK(udev_monitor_filter_add_match_subsystem_devtype(monitor, "usb",
                                                        "usb_device") == 0);
  CHECK(udev_monitor_filter_add_match_subsystem_devtype(monitor, "input",
                                                        nullptr) == 0);
  udev_device *first = udev_monitor_receive_device(monitor);
  CHECK(Text(udev_device_get_action(first)) == "change");
  udev_device *second = udev_monitor_receive_device(monitor);
  CHECK(Text(udev_device_get_action(second)) == "remove");
  udev_device_unref(first);
  udev_device_unref(second);
  udev_monitor_unref(monitor);
  udev_unref(context);
}

void TestAMonitorKeepsItsContextAlive(const Tree &tree) {
  AddMouse(tree);
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_monitor *monitor = Monitor(context, {MouseEvent("add")});
  CHECK(udev_unref(context) == context);  // the monitor still holds it
  udev_device *device = udev_monitor_receive_device(monitor);
  CHECK(device != nullptr);
  udev_device_unref(device);
  udev_monitor_unref(monitor);
}

void TestTheFdIsTheSourcesFd(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_monitor *monitor = Monitor(context, {});
  CHECK(udev_monitor_get_fd(monitor) == ScriptedSource::kFd);
  udev_monitor_unref(monitor);
  udev_unref(context);
}

void TestNullArgumentsFail(const Tree &tree) {
  CHECK(udev_monitor_unref(nullptr) == nullptr);
  CHECK(udev_monitor_enable_receiving(nullptr) == -EINVAL);
  CHECK(udev_monitor_get_fd(nullptr) == -EINVAL);
  CHECK(udev_monitor_filter_add_match_subsystem_devtype(nullptr, "x",
                                                        nullptr) == -EINVAL);
  errno = 0;
  CHECK(udev_monitor_receive_device(nullptr) == nullptr);
  CHECK(errno == EINVAL);
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_monitor *monitor = Monitor(context, {});
  CHECK(udev_monitor_filter_add_match_subsystem_devtype(monitor, nullptr,
                                                        nullptr) == -EINVAL);
  udev_monitor_unref(monitor);
  udev_unref(context);
}

}  // namespace

int main(int argc, char *argv[]) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const std::string scratch =
      arguments.size() > 1 ? arguments[1] : fs::temp_directory_path().string();
  std::error_code error;
  fs::create_directories(scratch, error);
  const std::vector<void (*)(const Tree &)> cases = {
      TestTheKernelsMonitorTakesTheNamesUdevAndKernel,
      TestAnyOtherNameFailsWithEinval,
      TestARealSocketWithNothingPendingFailsWithEagain,
      TestAReceivedEventIsADeviceWithItsActionAndProperties,
      TestAnEmptyQueueFailsWithEagainAndAnErrorKeepsItsErrno,
      TestTheFiltersChooseTheEventsReceived,
      TestAMonitorKeepsItsContextAlive,
      TestTheFdIsTheSourcesFd,
      TestNullArgumentsFail,
  };
  for (const auto test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
  return check_status();
}
