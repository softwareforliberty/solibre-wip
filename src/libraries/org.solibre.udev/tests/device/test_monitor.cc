// Covers: gui-toolchain R21, R23, R24
//
// A monitor over a scripted event source: the messages it drops, the filters,
// the device an event becomes, and the errors and the empty queue.
#include <cerrno>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../device_support.h"
#include "../fake_mouse.h"
#include "../fake_tree.h"
#include "../scripted_source.h"
#include "device/context.h"
#include "device/device.h"
#include "device/monitor.h"

namespace {

using solibre::udev::AddMouse;
using solibre::udev::Context;
using solibre::udev::Device;
using solibre::udev::Kernel;
using solibre::udev::kUserspacePort;
using solibre::udev::Monitor;
using solibre::udev::MouseEvent;
using solibre::udev::OpenContext;
using solibre::udev::Scripted;
using solibre::udev::ScriptedSource;
using solibre::udev::Tree;
using solibre::udev::Value;

Monitor MakeMonitor(std::deque<Scripted> script) {
  return Monitor(std::make_unique<ScriptedSource>(std::move(script)));
}

// Receives once, failing the case on an error. Gives `nullopt` for an empty
// queue.
std::optional<Device> ReceiveOne(Monitor &monitor, const Context &context) {
  auto received = monitor.Receive(context);
  CHECK(received.has_value());
  if (!received.has_value()) {
    return std::nullopt;
  }
  return std::move(*received);
}

// The action of the next device, or "none" for an empty queue.
std::string Next(Monitor &monitor, const Context &context) {
  const auto device = ReceiveOne(monitor, context);
  return device.has_value() ? device->action : "none";
}

void TestNothingPendingGivesNoDevice(const Tree &tree) {
  Monitor monitor = MakeMonitor({});
  CHECK(Next(monitor, OpenContext(tree)) == "none");
}

void TestTheFdIsTheSourcesFd() {
  const Monitor monitor = MakeMonitor({});
  CHECK(monitor.Fd() == ScriptedSource::kFd);
}

void TestAnEventBecomesADeviceWithItsAction(const Tree &tree) {
  AddMouse(tree);
  Monitor monitor = MakeMonitor({MouseEvent("add")});
  const Context context = OpenContext(tree);
  const auto device = ReceiveOne(monitor, context);
  if (!device) {
    return;
  }
  CHECK(device->action == "add");
  CHECK(device->sysname == "event1");
  CHECK(device->syspath ==
        tree.Root() + "/devices/virtual/input/input1/event1");
  CHECK(device->devnode == "/dev/input/event1");
}

void TestTheEventsAreGivenInOrder(const Tree &tree) {
  Monitor monitor = MakeMonitor(
      {MouseEvent("add"), MouseEvent("change"), MouseEvent("bind")});
  const Context context = OpenContext(tree);
  CHECK(Next(monitor, context) == "add");
  CHECK(Next(monitor, context) == "change");
  CHECK(Next(monitor, context) == "bind");
  CHECK(Next(monitor, context) == "none");
}

void TestAMessageNotFromTheKernelIsSkipped(const Tree &tree) {
  Scripted other = MouseEvent("add");
  other.sender = kUserspacePort;
  Monitor monitor = MakeMonitor({other, MouseEvent("change")});
  CHECK(Next(monitor, OpenContext(tree)) == "change");
}

void TestATruncatedMessageIsSkipped(const Tree &tree) {
  Scripted cut = MouseEvent("add");
  cut.truncated = true;
  Monitor monitor = MakeMonitor({cut, MouseEvent("change")});
  CHECK(Next(monitor, OpenContext(tree)) == "change");
}

void TestAMessageLackingAFieldIsSkipped(const Tree &tree) {
  Monitor monitor = MakeMonitor(
      {Kernel({"DEVPATH=/devices/x", "SUBSYSTEM=input"}),
       Kernel({"ACTION=add", "SUBSYSTEM=input"}),
       Kernel({"ACTION=add", "DEVPATH=/devices/x"}), MouseEvent("change")});
  CHECK(Next(monitor, OpenContext(tree)) == "change");
}

void TestSkippedMessagesThenNothingGiveNoDevice(const Tree &tree) {
  Scripted other = MouseEvent("add");
  other.sender = kUserspacePort;
  Monitor monitor = MakeMonitor({other, other});
  CHECK(Next(monitor, OpenContext(tree)) == "none");
}

void TestASourceErrorIsGivenAsItIs(const Tree &tree) {
  Scripted failed;
  failed.error = ENOBUFS;
  Monitor monitor = MakeMonitor({failed});
  const auto received = monitor.Receive(OpenContext(tree));
  CHECK(!received.has_value());
  if (!received.has_value()) {
    CHECK(received.error() == ENOBUFS);
  }
}

void TestWithNoFilterEveryEventPasses(const Tree &tree) {
  Monitor monitor = MakeMonitor(
      {Kernel({"ACTION=add", "DEVPATH=/devices/a", "SUBSYSTEM=block"}),
       MouseEvent("change")});
  const Context context = OpenContext(tree);
  CHECK(Next(monitor, context) == "add");
  CHECK(Next(monitor, context) == "change");
}

void TestOnlyEventsOfAFilteredSubsystemPass(const Tree &tree) {
  Monitor monitor = MakeMonitor(
      {Kernel({"ACTION=add", "DEVPATH=/devices/a", "SUBSYSTEM=block"}),
       Kernel({"ACTION=bind", "DEVPATH=/devices/b", "SUBSYSTEM=tty"}),
       MouseEvent("change")});
  monitor.AddFilter("input", std::nullopt);
  monitor.AddFilter("tty", std::nullopt);
  const Context context = OpenContext(tree);
  CHECK(Next(monitor, context) == "bind");
  CHECK(Next(monitor, context) == "change");
}

void TestAFilterWithADevtypeNeedsThatDevtype(const Tree &tree) {
  Monitor monitor = MakeMonitor(
      {Kernel({"ACTION=add", "DEVPATH=/devices/a", "SUBSYSTEM=usb",
               "DEVTYPE=usb_interface"}),
       Kernel({"ACTION=bind", "DEVPATH=/devices/b", "SUBSYSTEM=usb"}),
       Kernel({"ACTION=change", "DEVPATH=/devices/c", "SUBSYSTEM=usb",
               "DEVTYPE=usb_device"})});
  monitor.AddFilter("usb", "usb_device");
  CHECK(Next(monitor, OpenContext(tree)) == "change");
}

void TestTheInputPropertiesAreWorkedOutWhenTheEventIsReceived(
    const Tree &tree) {
  Monitor monitor = MakeMonitor({MouseEvent("add")});
  const Context context = OpenContext(tree);
  // The capabilities appear after the monitor is made, before the receive.
  AddMouse(tree);
  const auto device = ReceiveOne(monitor, context);
  CHECK(device.has_value() && Value(*device, "ID_INPUT_MOUSE") == "1");
}

void TestARemoveEventCarriesNoInputProperties(const Tree &tree) {
  AddMouse(tree);
  Monitor monitor = MakeMonitor({MouseEvent("remove")});
  const auto device = ReceiveOne(monitor, OpenContext(tree));
  CHECK(device.has_value() && Value(*device, "ID_INPUT") == "-" &&
        Value(*device, "DEVNAME") == "/dev/input/event1");
}

void TestADeviceWhoseCapabilitiesCannotBeReadCarriesOnlyTheEventsProperties(
    const Tree &tree) {
  Monitor monitor = MakeMonitor({MouseEvent("add")});
  const auto device = ReceiveOne(monitor, OpenContext(tree));
  CHECK(device.has_value() && Value(*device, "ID_INPUT") == "-" &&
        Value(*device, "MAJOR") == "13");
}

}  // namespace

int main(int argc, char *argv[]) {
  TestTheFdIsTheSourcesFd();
  solibre::udev::RunTreeCases(
      argc, argv,
      {
          TestNothingPendingGivesNoDevice,
          TestAnEventBecomesADeviceWithItsAction,
          TestTheEventsAreGivenInOrder,
          TestAMessageNotFromTheKernelIsSkipped,
          TestATruncatedMessageIsSkipped,
          TestAMessageLackingAFieldIsSkipped,
          TestSkippedMessagesThenNothingGiveNoDevice,
          TestASourceErrorIsGivenAsItIs,
          TestWithNoFilterEveryEventPasses,
          TestOnlyEventsOfAFilteredSubsystemPass,
          TestAFilterWithADevtypeNeedsThatDevtype,
          TestTheInputPropertiesAreWorkedOutWhenTheEventIsReceived,
          TestARemoveEventCarriesNoInputProperties,
          TestADeviceWhoseCapabilitiesCannotBeReadCarriesOnlyTheEventsProperties,
      });
  return check_status();
}
