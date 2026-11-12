// Covers: gui-toolchain R18, R19, R20, R21, R25
//
// The context and the devices read from fake sysfs trees: a device's fields,
// the paths that name no device, a device by its number, its nearest parent,
// its attributes, and the input properties worked out on the way.
#include <sys/sysmacros.h>

#include <cerrno>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "../fake_tree.h"
#include "core/uevent.h"
#include "device/context.h"
#include "device/device.h"

namespace {

using solibre::udev::AsNobody;
using solibre::udev::Context;
using solibre::udev::Device;
using solibre::udev::DeviceFromEvent;
using solibre::udev::FindProperty;
using solibre::udev::LoadDevice;
using solibre::udev::LoadDeviceByDevnum;
using solibre::udev::LoadParent;
using solibre::udev::ReadSysattr;
using solibre::udev::Tree;
using solibre::udev::Uevent;

constexpr std::string_view kDevicesRoot = "/dev";
constexpr std::string_view kMouse = "devices/virtual/input/input1";
constexpr std::string_view kMouseNode = "devices/virtual/input/input1/event1";

// The devices of a PS/2 mouse: an input device with its capabilities and its
// event device, which has none of its own, and the links to the event device.
void AddMouse(const Tree &tree, std::string_view bustype = "0011") {
  const std::string input(kMouse);
  tree.File(input + "/uevent", "PRODUCT=11/2/6/0\nNAME=\"Mouse\"\n");
  tree.Link(input + "/subsystem", "../../../../class/input");
  tree.File(input + "/id/bustype", std::string(bustype) + "\n");
  tree.File(input + "/capabilities/ev", "7\n");
  tree.File(input + "/capabilities/key",
            "1f0000 0000000000000000 0000000000000000 0000000000000000 "
            "0000000000000000\n");
  tree.File(input + "/capabilities/rel", "143\n");
  tree.File(input + "/capabilities/abs", "0\n");
  tree.File(input + "/capabilities/sw", "0\n");
  tree.File(input + "/properties", "0\n");
  const std::string node(kMouseNode);
  tree.File(node + "/uevent", "MAJOR=13\nMINOR=65\nDEVNAME=input/event1\n");
  tree.Link(node + "/subsystem", "../../../../../class/input");
  tree.Link("dev/char/13:65", "../../" + node);
  tree.Link("class/input/event1", "../../" + node);
}

Context OpenContext(const Tree &tree) {
  auto context = Context::Open(tree.Root(), std::string(kDevicesRoot));
  CHECK(context.has_value());
  return std::move(*context);
}

std::string Syspath(const Tree &tree, std::string_view relative) {
  return tree.Root() + "/" + std::string(relative);
}

// The value of a property, or "-" when the device has none.
std::string Value(const Device &device, std::string_view name) {
  const auto value = FindProperty(device.properties, name);
  return value.has_value() ? std::string(*value) : "-";
}

// The errno of a failed result, or 0 for one that succeeded.
template <typename T>
int ErrorOf(const std::expected<T, int> &result) {
  return result.has_value() ? 0 : result.error();
}

// Reads a device the case expects to be there.
std::optional<Device> Load(const Context &context, const std::string &path) {
  auto device = LoadDevice(context, path);
  CHECK(device.has_value());
  if (!device.has_value()) {
    return std::nullopt;
  }
  return std::move(*device);
}

// Reads the device at `relative` beneath the tree's root.
std::optional<Device> LoadAt(const Tree &tree, std::string_view relative) {
  return Load(OpenContext(tree), Syspath(tree, relative));
}

void TestAContextHoldsItsTwoRoots(const Tree &tree) {
  const Context context = OpenContext(tree);
  CHECK(context.Files().Root() == tree.Root());
  CHECK(context.DevicesRoot() == kDevicesRoot);
}

void TestAContextNeedsAFolderForTheSysfsRoot(const Tree &tree) {
  CHECK(ErrorOf(Context::Open(tree.Root() + "/none", "/dev")) == ENOENT);
}

void TestADeviceIsReadFromItsFolder(const Tree &tree) {
  AddMouse(tree);
  const auto device = LoadAt(tree, kMouseNode);
  if (!device) {
    return;
  }
  CHECK(device->syspath == Syspath(tree, kMouseNode));
  CHECK(device->sysname == "event1");
  CHECK(device->subsystem == "input");
  CHECK(device->devtype.empty());
  CHECK(device->devnum == makedev(13, 65));
  CHECK(device->devnode == "/dev/input/event1");
  CHECK(device->action.empty());
}

void TestTheDevicePropertiesAreTheUeventAndThePathsAndTheDevnode(
    const Tree &tree) {
  AddMouse(tree);
  const auto device = LoadAt(tree, kMouseNode);
  if (!device) {
    return;
  }
  CHECK(Value(*device, "DEVNAME") == "/dev/input/event1");
  CHECK(Value(*device, "DEVPATH") == "/" + std::string(kMouseNode));
  CHECK(Value(*device, "SUBSYSTEM") == "input");
  CHECK(Value(*device, "MAJOR") == "13");
}

void TestADeviceWithoutDevnameHasNoDevnodeAndNoNumber(const Tree &tree) {
  AddMouse(tree);
  const auto device = LoadAt(tree, kMouse);
  if (!device) {
    return;
  }
  CHECK(!device->devnode.has_value());
  CHECK(device->devnum == 0);
  CHECK(Value(*device, "NAME") == "\"Mouse\"");
}

void TestTheDevtypeComesFromTheUevent(const Tree &tree) {
  tree.File("devices/pci0/usb1/uevent", "DEVTYPE=usb_device\n");
  const auto device = LoadAt(tree, "devices/pci0/usb1");
  if (!device) {
    return;
  }
  CHECK(device->devtype == "usb_device");
  CHECK(device->subsystem.empty());
}

void TestTheSysAliasIsReadUnderTheRoot(const Tree &tree) {
  AddMouse(tree);
  const auto device =
      Load(OpenContext(tree), "/sys/" + std::string(kMouseNode));
  if (!device) {
    return;
  }
  CHECK(device->syspath == Syspath(tree, kMouseNode));
}

void TestALinkResolvesToTheDeviceItLeadsTo(const Tree &tree) {
  AddMouse(tree);
  const auto device = LoadAt(tree, "class/input/event1");
  if (!device) {
    return;
  }
  CHECK(device->syspath == Syspath(tree, kMouseNode));
}

void TestAFolderWithoutAUeventFileOrAMissingPathIsNoDevice(const Tree &tree) {
  tree.Dir("devices/virtual/empty");
  tree.File("devices/virtual/plain", "x");
  const Context context = OpenContext(tree);
  for (const char *path : {"devices/virtual/empty", "devices/virtual/none",
                           "devices/virtual/plain/uevent"}) {
    CHECK(ErrorOf(LoadDevice(context, Syspath(tree, path))) == ENODEV);
  }
}

void TestNothingOutsideTheDevicesFolderIsADevice(const Tree &tree) {
  tree.File("module/psmouse/uevent", "x=1\n");
  tree.File("bus/platform/drivers/i8042/uevent", "x=1\n");
  tree.File("uevent", "x=1\n");
  tree.File("devices/uevent", "x=1\n");
  const Context context = OpenContext(tree);
  for (const char *path :
       {"module/psmouse", "bus/platform/drivers/i8042", "", "devices"}) {
    CHECK(ErrorOf(LoadDevice(context, Syspath(tree, path))) == ENODEV);
  }
}

void TestAPathOutsideTheRootIsInvalid(const Tree &tree) {
  const Context context = OpenContext(tree);
  for (const char *path : {"/etc/passwd", "relative/path", ""}) {
    CHECK(ErrorOf(LoadDevice(context, path)) == EINVAL);
  }
  CHECK(ErrorOf(LoadDevice(context, tree.Root() + "/devices/../../x")) ==
        EINVAL);
}

void TestAnUnreadableUeventFileKeepsItsError(const Tree &tree) {
  tree.File("devices/secret/uevent", "x=1\n");
  tree.MakePrivate("devices/secret/uevent");
  const std::string root = tree.Root();
  CHECK(AsNobody([&root] {
    auto context = Context::Open(root, "/dev");
    return context.has_value() &&
           ErrorOf(LoadDevice(*context, root + "/devices/secret")) == EACCES;
  }));
}

void TestADeviceIsFoundByItsNumber(const Tree &tree) {
  AddMouse(tree);
  const auto device =
      LoadDeviceByDevnum(OpenContext(tree), 'c', makedev(13, 65));
  CHECK(device.has_value());
  if (device.has_value()) {
    CHECK(device->syspath == Syspath(tree, kMouseNode));
  }
}

void TestABlockDeviceIsFoundThroughTheBlockFolder(const Tree &tree) {
  tree.File("devices/virtual/block/vda/uevent", "MAJOR=253\nMINOR=0\n");
  tree.Link("dev/block/253:0", "../../devices/virtual/block/vda");
  const Context context = OpenContext(tree);
  const auto block = LoadDeviceByDevnum(context, 'b', makedev(253, 0));
  CHECK(block.has_value());
  if (block.has_value()) {
    CHECK(block->sysname == "vda");
  }
  CHECK(ErrorOf(LoadDeviceByDevnum(context, 'c', makedev(253, 0))) == ENODEV);
}

void TestANumberWithNoDeviceOrAnUnknownTypeFails(const Tree &tree) {
  AddMouse(tree);
  const Context context = OpenContext(tree);
  CHECK(ErrorOf(LoadDeviceByDevnum(context, 'c', makedev(13, 66))) == ENODEV);
  CHECK(ErrorOf(LoadDeviceByDevnum(context, 'x', makedev(13, 65))) == EINVAL);
}

void TestANumberThatIsNotALinkIsNoDevice(const Tree &tree) {
  tree.File("dev/char/1:1", "x");
  CHECK(ErrorOf(LoadDeviceByDevnum(OpenContext(tree), 'c', makedev(1, 1))) ==
        ENODEV);
}

void TestALargeNumberIsSplitIntoItsMajorAndMinor(const Tree &tree) {
  tree.File("devices/virtual/big/uevent", "MAJOR=4000\nMINOR=70000\n");
  tree.Link("dev/char/4000:70000", "../../devices/virtual/big");
  CHECK(LoadDeviceByDevnum(OpenContext(tree), 'c', makedev(4000, 70000))
            .has_value());
}

void TestTheParentIsTheNearestFolderThatIsADevice(const Tree &tree) {
  tree.File("devices/a/uevent", "DEVTYPE=top\n");
  tree.File("devices/a/b/c/uevent", "x=1\n");
  const Context context = OpenContext(tree);
  const auto child = Load(context, Syspath(tree, "devices/a/b/c"));
  if (!child) {
    return;
  }
  const auto parent = LoadParent(context, *child);
  CHECK(parent.has_value());
  if (parent.has_value()) {
    CHECK(parent->syspath == Syspath(tree, "devices/a"));
    CHECK(parent->devtype == "top");
  }
}

void TestTheTopDeviceHasNoParent(const Tree &tree) {
  tree.File("devices/a/uevent", "x=1\n");
  tree.File("uevent", "x=1\n");
  const Context context = OpenContext(tree);
  const auto top = Load(context, Syspath(tree, "devices/a"));
  if (!top) {
    return;
  }
  CHECK(ErrorOf(LoadParent(context, *top)) == ENOENT);
}

void TestTheParentOfTheMouseIsItsInputDevice(const Tree &tree) {
  AddMouse(tree);
  const Context context = OpenContext(tree);
  const auto node = Load(context, Syspath(tree, kMouseNode));
  if (!node) {
    return;
  }
  const auto parent = LoadParent(context, *node);
  CHECK(parent.has_value());
  if (parent.has_value()) {
    CHECK(parent->syspath == Syspath(tree, kMouse));
  }
}

void TestAnAttributeIsReadWithoutItsTrailingNewlines(const Tree &tree) {
  AddMouse(tree);
  tree.File(std::string(kMouse) + "/name", "Mouse\n\r\n");
  tree.File(std::string(kMouse) + "/blank", "");
  const Context context = OpenContext(tree);
  const auto device = Load(context, Syspath(tree, kMouse));
  if (!device) {
    return;
  }
  const auto name = ReadSysattr(context, *device, "name");
  CHECK(name.has_value() && *name == "Mouse");
  const auto blank = ReadSysattr(context, *device, "blank");
  CHECK(blank.has_value() && blank->empty());
  CHECK(ErrorOf(ReadSysattr(context, *device, "none")) == ENOENT);
}

void TestALinkAttributeGivesTheLastComponentOfItsTarget(const Tree &tree) {
  AddMouse(tree);
  tree.Link(std::string(kMouse) + "/driver",
            "../../../bus/platform/drivers/psmouse");
  const Context context = OpenContext(tree);
  const auto device = Load(context, Syspath(tree, kMouse));
  if (!device) {
    return;
  }
  const auto driver = ReadSysattr(context, *device, "driver");
  CHECK(driver.has_value() && *driver == "psmouse");
}

void TestAnAttributeTheCallerCannotReadIsRefusedWithEacces(const Tree &tree) {
  AddMouse(tree);
  tree.File(std::string(kMouse) + "/product_serial", "secret\n");
  tree.MakePrivate(std::string(kMouse) + "/product_serial");
  tree.File(std::string(kMouse) + "/name", "Mouse\n");
  const std::string root = tree.Root();
  const std::string path = Syspath(tree, kMouse);
  CHECK(AsNobody([&root, &path] {
    auto context = Context::Open(root, "/dev");
    if (!context.has_value()) {
      return false;
    }
    const auto device = LoadDevice(*context, path);
    if (!device.has_value()) {
      return false;
    }
    const auto name = ReadSysattr(*context, *device, "name");
    return ErrorOf(ReadSysattr(*context, *device, "product_serial")) ==
               EACCES &&
           name.has_value() && *name == "Mouse";
  }));
}

void TestAnInputDeviceAndItsEventDeviceGetTheInputProperties(const Tree &tree) {
  AddMouse(tree);
  // The event device has no capabilities of its own: its parent's are read.
  for (const std::string_view relative : {kMouse, kMouseNode}) {
    const auto device = LoadAt(tree, relative);
    CHECK(device.has_value() && Value(*device, "ID_INPUT") == "1" &&
          Value(*device, "ID_INPUT_MOUSE") == "1" &&
          Value(*device, "ID_INPUT_KEYBOARD") == "-");
  }
}

void TestTheBusTypeDecidesAPointingStick(const Tree &tree) {
  AddMouse(tree, "0018");
  tree.File(std::string(kMouse) + "/capabilities/key",
            "30000 0000000000000000 0000000000000000 0000000000000000 "
            "0000000000000000\n");
  tree.File(std::string(kMouse) + "/capabilities/rel", "3\n");
  const auto device = LoadAt(tree, kMouse);
  CHECK(device.has_value() && Value(*device, "ID_INPUT_POINTINGSTICK") == "1");
}

void TestADeviceOfAnotherSubsystemGetsNoInputProperties(const Tree &tree) {
  AddMouse(tree);
  tree.Link(std::string(kMouse) + "/subsystem", "../../../../class/other");
  const auto device = LoadAt(tree, kMouse);
  CHECK(device.has_value() && Value(*device, "ID_INPUT") == "-");
}

void TestAnInputDeviceWithNoCapabilitiesGetsOnlyTheUeventProperties(
    const Tree &tree) {
  tree.File("devices/virtual/input/input9/uevent", "NAME=\"none\"\n");
  tree.Link("devices/virtual/input/input9/subsystem",
            "../../../../class/input");
  const auto bare = LoadAt(tree, "devices/virtual/input/input9");
  CHECK(bare.has_value() && Value(*bare, "ID_INPUT") == "-" &&
        Value(*bare, "NAME") == "\"none\"");
}

// An event for the mouse's event device, as AcceptUevent reads it.
Uevent MouseEvent(std::string_view action) {
  Uevent event;
  event.action = std::string(action);
  event.devpath = "/" + std::string(kMouseNode);
  event.subsystem = "input";
  event.properties = {{.name = "ACTION", .value = event.action},
                      {.name = "DEVPATH", .value = event.devpath},
                      {.name = "SUBSYSTEM", .value = "input"},
                      {.name = "DEVTYPE", .value = "mouse"},
                      {.name = "MAJOR", .value = "13"},
                      {.name = "MINOR", .value = "65"},
                      {.name = "DEVNAME", .value = "input/event1"}};
  return event;
}

void TestAnEventBecomesADeviceWithTheEventsFields(const Tree &tree) {
  const Device device =
      DeviceFromEvent(OpenContext(tree), MouseEvent("change"));
  CHECK(device.action == "change");
  CHECK(device.syspath == Syspath(tree, kMouseNode));
  CHECK(device.sysname == "event1");
  CHECK(device.subsystem == "input");
  CHECK(device.devtype == "mouse");
  CHECK(device.devnum == makedev(13, 65));
  CHECK(device.devnode == "/dev/input/event1");
}

void TestAnEventsPropertiesAreItsMessageWithTheDevnode(const Tree &tree) {
  const Device device = DeviceFromEvent(OpenContext(tree), MouseEvent("add"));
  CHECK(Value(device, "ACTION") == "add");
  CHECK(Value(device, "DEVNAME") == "/dev/input/event1");
  CHECK(Value(device, "MAJOR") == "13");
}

void TestAnEventOfAnInputDeviceGetsTheInputProperties(const Tree &tree) {
  AddMouse(tree);
  const Device device = DeviceFromEvent(OpenContext(tree), MouseEvent("add"));
  CHECK(Value(device, "ID_INPUT") == "1");
  CHECK(Value(device, "ID_INPUT_MOUSE") == "1");
}

void TestARemoveEventGetsNoInputProperties(const Tree &tree) {
  AddMouse(tree);
  const Device device =
      DeviceFromEvent(OpenContext(tree), MouseEvent("remove"));
  CHECK(Value(device, "ID_INPUT") == "-");
  CHECK(Value(device, "DEVNAME") == "/dev/input/event1");
}

void TestAnEventWhoseDeviceCannotBeReadGetsNoInputProperties(const Tree &tree) {
  const Device device = DeviceFromEvent(OpenContext(tree), MouseEvent("add"));
  CHECK(Value(device, "ID_INPUT") == "-");
  CHECK(Value(device, "SUBSYSTEM") == "input");
}

void TestAnEventsPathNeedsNoLeadingSlash(const Tree &tree) {
  Uevent event = MouseEvent("add");
  event.devpath = std::string(kMouseNode);
  const Device device = DeviceFromEvent(OpenContext(tree), event);
  CHECK(device.syspath == Syspath(tree, kMouseNode));
  CHECK(device.sysname == "event1");
}

}  // namespace

int main(int argc, char *argv[]) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const std::string scratch =
      arguments.size() > 1 ? arguments[1]
                           : std::filesystem::temp_directory_path().string();
  std::error_code error;
  std::filesystem::create_directories(scratch, error);
  const std::vector<void (*)(const Tree &)> cases = {
      TestAContextHoldsItsTwoRoots,
      TestAContextNeedsAFolderForTheSysfsRoot,
      TestADeviceIsReadFromItsFolder,
      TestTheDevicePropertiesAreTheUeventAndThePathsAndTheDevnode,
      TestADeviceWithoutDevnameHasNoDevnodeAndNoNumber,
      TestTheDevtypeComesFromTheUevent,
      TestTheSysAliasIsReadUnderTheRoot,
      TestALinkResolvesToTheDeviceItLeadsTo,
      TestAFolderWithoutAUeventFileOrAMissingPathIsNoDevice,
      TestNothingOutsideTheDevicesFolderIsADevice,
      TestAPathOutsideTheRootIsInvalid,
      TestAnUnreadableUeventFileKeepsItsError,
      TestADeviceIsFoundByItsNumber,
      TestABlockDeviceIsFoundThroughTheBlockFolder,
      TestANumberWithNoDeviceOrAnUnknownTypeFails,
      TestANumberThatIsNotALinkIsNoDevice,
      TestALargeNumberIsSplitIntoItsMajorAndMinor,
      TestTheParentIsTheNearestFolderThatIsADevice,
      TestTheTopDeviceHasNoParent,
      TestTheParentOfTheMouseIsItsInputDevice,
      TestAnAttributeIsReadWithoutItsTrailingNewlines,
      TestALinkAttributeGivesTheLastComponentOfItsTarget,
      TestAnAttributeTheCallerCannotReadIsRefusedWithEacces,
      TestAnInputDeviceAndItsEventDeviceGetTheInputProperties,
      TestTheBusTypeDecidesAPointingStick,
      TestADeviceOfAnotherSubsystemGetsNoInputProperties,
      TestAnInputDeviceWithNoCapabilitiesGetsOnlyTheUeventProperties,
      TestAnEventBecomesADeviceWithTheEventsFields,
      TestAnEventsPropertiesAreItsMessageWithTheDevnode,
      TestAnEventOfAnInputDeviceGetsTheInputProperties,
      TestARemoveEventGetsNoInputProperties,
      TestAnEventWhoseDeviceCannotBeReadGetsNoInputProperties,
      TestAnEventsPathNeedsNoLeadingSlash,
  };
  for (const auto test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
  return check_status();
}
