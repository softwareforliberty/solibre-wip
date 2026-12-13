// Covers: gui-toolchain R17, R23, R24, R27
//
// The monitor functions, through libudev.h: the names the kernel's monitor
// takes, a real socket with nothing pending, and monitors over a scripted
// source for the filters, the devices received and the references.
#include <cerrno>
#include <deque>
#include <memory>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../api_support.h"
#include "../c_text.h"
#include "../fake_mouse.h"
#include "../fake_tree.h"
#include "../scripted_source.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

using solibre::udev::AddMouse;
using solibre::udev::Kernel;
using solibre::udev::MakeContext;
using solibre::udev::MakeMonitor;
using solibre::udev::MouseEvent;
using solibre::udev::NullSetsErrno;
using solibre::udev::Scripted;
using solibre::udev::ScriptedSource;
using solibre::udev::Session;
using solibre::udev::Text;
using solibre::udev::Tree;

// A monitor over the events, which the case releases.
udev_monitor *Monitor(udev *context, std::deque<Scripted> events) {
  return MakeMonitor(context,
                     std::make_unique<ScriptedSource>(std::move(events)));
}

void TestTheKernelsMonitorTakesTheNamesUdevAndKernel(const Tree &tree) {
  const Session session(tree);
  udev *context = session.Context();
  for (const char *name : {"udev", "kernel"}) {
    udev_monitor *monitor = udev_monitor_new_from_netlink(context, name);
    CHECK(monitor != nullptr);
    CHECK(udev_monitor_unref(monitor) == nullptr);
  }
}

void TestAnyOtherNameFailsWithEinval(const Tree &tree) {
  const Session session(tree);
  udev *context = session.Context();
  for (const char *name : {"", "Udev", "udevx", "other"}) {
    CHECK(NullSetsErrno([&] {
            return udev_monitor_new_from_netlink(context, name);
          }) == EINVAL);
  }
  CHECK(NullSetsErrno([&] {
          return udev_monitor_new_from_netlink(context, nullptr);
        }) == EINVAL);
  CHECK(NullSetsErrno([&] {
          return udev_monitor_new_from_netlink(nullptr, "udev");
        }) == EINVAL);
}

void TestARealSocketWithNothingPendingFailsWithEagain(const Tree &tree) {
  const Session session(tree);
  udev *context = session.Context();
  udev_monitor *monitor = udev_monitor_new_from_netlink(context, "udev");
  // The host's own events, such as a container's network device, can reach the
  // socket, so only events of a subsystem no device has pass: whatever the
  // host sends is skipped and the socket is empty.
  CHECK(udev_monitor_filter_add_match_subsystem_devtype(monitor, "solibre-none",
                                                        nullptr) == 0);
  CHECK(udev_monitor_enable_receiving(monitor) == 0);
  CHECK(udev_monitor_get_fd(monitor) >= 0);
  CHECK(NullSetsErrno([&] { return udev_monitor_receive_device(monitor); }) ==
        EAGAIN);
  udev_monitor_unref(monitor);
}

void TestAReceivedEventIsADeviceWithItsActionAndProperties(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  udev *context = session.Context();
  udev_monitor *monitor = Monitor(context, {MouseEvent("add")});
  udev_device *device = udev_monitor_receive_device(monitor);
  CHECK(device != nullptr);
  CHECK(Text(udev_device_get_action(device)) == "add");
  CHECK(Text(udev_device_get_sysname(device)) == "event1");
  CHECK(Text(udev_device_get_property_value(device, "ID_INPUT_MOUSE")) == "1");
  CHECK(udev_device_get_udev(device) == context);
  udev_device_unref(device);
  udev_monitor_unref(monitor);
}

void TestAnEmptyQueueFailsWithEagainAndAnErrorKeepsItsErrno(const Tree &tree) {
  const Session session(tree);
  udev *context = session.Context();
  Scripted failed;
  failed.error = ENOBUFS;
  udev_monitor *monitor = Monitor(context, {failed});
  CHECK(NullSetsErrno([&] { return udev_monitor_receive_device(monitor); }) ==
        ENOBUFS);
  CHECK(NullSetsErrno([&] { return udev_monitor_receive_device(monitor); }) ==
        EAGAIN);
  udev_monitor_unref(monitor);
}

void TestTheFiltersChooseTheEventsReceived(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  udev *context = session.Context();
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
  const Session session(tree);
  udev *context = session.Context();
  udev_monitor *monitor = Monitor(context, {});
  CHECK(udev_monitor_get_fd(monitor) == ScriptedSource::kFd);
  udev_monitor_unref(monitor);
}

void TestNullArgumentsFail(const Tree &tree) {
  CHECK(udev_monitor_unref(nullptr) == nullptr);
  CHECK(udev_monitor_enable_receiving(nullptr) == -EINVAL);
  CHECK(udev_monitor_get_fd(nullptr) == -EINVAL);
  CHECK(udev_monitor_filter_add_match_subsystem_devtype(nullptr, "x",
                                                        nullptr) == -EINVAL);
  CHECK(NullSetsErrno([&] { return udev_monitor_receive_device(nullptr); }) ==
        EINVAL);
  const Session session(tree);
  udev *context = session.Context();
  udev_monitor *monitor = Monitor(context, {});
  CHECK(udev_monitor_filter_add_match_subsystem_devtype(monitor, nullptr,
                                                        nullptr) == -EINVAL);
  udev_monitor_unref(monitor);
}

}  // namespace

int main(int argc, char *argv[]) {
  solibre::udev::RunTreeCases(
      argc, argv,
      {
          TestTheKernelsMonitorTakesTheNamesUdevAndKernel,
          TestAnyOtherNameFailsWithEinval,
          TestARealSocketWithNothingPendingFailsWithEagain,
          TestAReceivedEventIsADeviceWithItsActionAndProperties,
          TestAnEmptyQueueFailsWithEagainAndAnErrorKeepsItsErrno,
          TestTheFiltersChooseTheEventsReceived,
          TestAMonitorKeepsItsContextAlive,
          TestTheFdIsTheSourcesFd,
          TestNullArgumentsFail,
      });
  return check_status();
}
