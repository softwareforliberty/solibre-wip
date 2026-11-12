// Covers: gui-toolchain R21, R23, R24
//
// A monitor over a scripted event source: the messages it drops, the filters,
// the device an event becomes, and the errors and the empty queue.
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "../fake_tree.h"
#include "core/ports.h"
#include "core/uevent.h"
#include "device/context.h"
#include "device/device.h"
#include "device/monitor.h"

namespace {

using solibre::udev::Context;
using solibre::udev::Datagram;
using solibre::udev::Device;
using solibre::udev::FindProperty;
using solibre::udev::Monitor;
using solibre::udev::Tree;
using solibre::udev::UeventSource;

constexpr std::uint32_t kKernel = 0;
constexpr std::uint32_t kUserspace = 1234;
constexpr int kScriptedFd = 42;

// One scripted receive: a datagram, or an errno.
struct Scripted {
  std::string bytes;
  std::uint32_t sender = kKernel;
  bool truncated = false;
  int error = 0;
};

// A source that gives its script in order, then reports nothing pending.
class ScriptedSource : public UeventSource {
 public:
  explicit ScriptedSource(std::deque<Scripted> script)
      : script_(std::move(script)) {}

  [[nodiscard]] std::expected<std::optional<Datagram>, int> Receive() override {
    if (script_.empty()) {
      return std::optional<Datagram>();
    }
    current_ = std::move(script_.front());
    script_.pop_front();
    if (current_.error != 0) {
      return std::unexpected(current_.error);
    }
    return Datagram{.bytes = current_.bytes,
                    .sender = current_.sender,
                    .truncated = current_.truncated};
  }

  [[nodiscard]] int Fd() const override { return kScriptedFd; }

 private:
  std::deque<Scripted> script_;
  Scripted current_;
};

// A kernel message: the pairs, each ended by a NUL.
std::string Message(std::initializer_list<std::string_view> pairs) {
  std::string bytes;
  for (const std::string_view pair : pairs) {
    bytes.append(pair);
    bytes.push_back('\0');
  }
  return bytes;
}

Scripted Kernel(std::initializer_list<std::string_view> pairs) {
  return Scripted{.bytes = Message(pairs)};
}

// An event on the mouse of the tree AddMouse makes.
Scripted MouseEvent(std::string_view action) {
  const std::string action_pair = "ACTION=" + std::string(action);
  return Kernel({action_pair, "DEVPATH=/devices/virtual/input/input1/event1",
                 "SUBSYSTEM=input", "MAJOR=13", "MINOR=65",
                 "DEVNAME=input/event1"});
}

void AddMouse(const Tree &tree) {
  const std::string input = "devices/virtual/input/input1";
  tree.File(input + "/capabilities/ev", "7\n");
  tree.File(input + "/capabilities/key",
            "1f0000 0000000000000000 0000000000000000 0000000000000000 "
            "0000000000000000\n");
  tree.File(input + "/capabilities/rel", "143\n");
  tree.File(input + "/id/bustype", "0011\n");
}

// The value of a property, or "-" when the device has none.
std::string Value(const Device &device, std::string_view name) {
  const auto value = FindProperty(device.properties, name);
  return value.has_value() ? std::string(*value) : "-";
}

Monitor MakeMonitor(std::deque<Scripted> script) {
  return Monitor(std::make_unique<ScriptedSource>(std::move(script)));
}

Context OpenContext(const Tree &tree) {
  auto context = Context::Open(tree.Root(), "/dev");
  CHECK(context.has_value());
  return std::move(*context);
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
  CHECK(monitor.Fd() == kScriptedFd);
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
  other.sender = kUserspace;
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
  other.sender = kUserspace;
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
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const std::string scratch =
      arguments.size() > 1 ? arguments[1]
                           : std::filesystem::temp_directory_path().string();
  std::error_code error;
  std::filesystem::create_directories(scratch, error);
  TestTheFdIsTheSourcesFd();
  const std::vector<void (*)(const Tree &)> cases = {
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
  };
  for (const auto test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
  return check_status();
}
