// Covers: gui-toolchain R17, R18, R19, R20, R25, R27
//
// The device functions, through libudev.h, over fake trees: what a device
// reports, how a missing or invalid one fails, its parents, its properties and
// attributes, and the counting and freeing of its references.
#include <sys/sysmacros.h>

#include <cerrno>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../api_support.h"
#include "../c_text.h"
#include "../fake_mouse.h"
#include "../fake_tree.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

using solibre::udev::AddMouse;
using solibre::udev::AddMouseWithUnreadableSerial;
using solibre::udev::AsNobody;
using solibre::udev::kMouse;
using solibre::udev::kMouseNode;
using solibre::udev::MakeContext;
using solibre::udev::NullSetsErrno;
using solibre::udev::ScopedDevice;
using solibre::udev::Session;
using solibre::udev::Text;
using solibre::udev::Tree;

// The failure of opening a path: its errno, or 0 for a device.
int OpenError(const Session &session, const std::string &path) {
  errno = 0;
  udev_device *device =
      udev_device_new_from_syspath(session.Context(), path.c_str());
  udev_device_unref(device);
  return device == nullptr ? errno : 0;
}

void TestADeviceReportsItsFields(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open(kMouseNode);
  CHECK(device != nullptr);
  const std::string syspath = tree.Root() + "/" + std::string(kMouseNode);
  CHECK(Text(udev_device_get_syspath(device)) == syspath);
  CHECK(Text(udev_device_get_sysname(device)) == "event1");
  CHECK(Text(udev_device_get_devnode(device)) == "/dev/input/event1");
  CHECK(udev_device_get_devnum(device) == makedev(13, 65));
  CHECK(udev_device_get_action(device) == nullptr);
  CHECK(udev_device_get_udev(device) == session.Context());
  CHECK(udev_device_get_is_initialized(device) == 1);
}

void TestADeviceWithoutDevnameHasNoDevnodeOrNumber(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open(kMouse);
  CHECK(udev_device_get_devnode(device) == nullptr);
  CHECK(udev_device_get_devnum(device) == 0);
}

void TestADeviceIsFoundByItsNumber(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  udev_device *device =
      udev_device_new_from_devnum(session.Context(), 'c', makedev(13, 65));
  CHECK(device != nullptr);
  CHECK(Text(udev_device_get_sysname(device)) == "event1");
  udev_device_unref(device);
  CHECK(NullSetsErrno([&] {
          return udev_device_new_from_devnum(session.Context(), 'c',
                                             makedev(1, 1));
        }) == ENODEV);
  CHECK(NullSetsErrno([&] {
          return udev_device_new_from_devnum(session.Context(), 'x',
                                             makedev(13, 65));
        }) == EINVAL);
}

void TestADeviceThatIsNotThereFailsWithEnodev(const Tree &tree) {
  tree.Dir("devices/virtual/empty");
  const Session session(tree);
  CHECK(OpenError(session, tree.Root() + "/devices/virtual/empty") == ENODEV);
  CHECK(OpenError(session, tree.Root() + "/devices/virtual/none") == ENODEV);
}

void TestAPathOutsideTheRootFailsWithEinval(const Tree &tree) {
  const Session session(tree);
  CHECK(OpenError(session, "/etc/passwd") == EINVAL);
  CHECK(OpenError(session, tree.Root() + "/devices/../../x") == EINVAL);
}

void TestNullArgumentsFailWithEinval(const Tree &tree) {
  const Session session(tree);
  CHECK(NullSetsErrno([&] {
          return udev_device_new_from_syspath(nullptr, "/x");
        }) == EINVAL);
  CHECK(NullSetsErrno([&] {
          return udev_device_new_from_syspath(session.Context(), nullptr);
        }) == EINVAL);
  CHECK(NullSetsErrno([&] {
          return udev_device_new_from_devnum(nullptr, 'c', 0);
        }) == EINVAL);
}

void TestEveryStringGetterGivesNothingForNoDevice() {
  CHECK(udev_device_get_syspath(nullptr) == nullptr);
  CHECK(udev_device_get_sysname(nullptr) == nullptr);
  CHECK(udev_device_get_devnode(nullptr) == nullptr);
  CHECK(udev_device_get_action(nullptr) == nullptr);
  CHECK(udev_device_get_property_value(nullptr, "A") == nullptr);
}

void TestEveryOtherGetterGivesNothingForNoDevice() {
  CHECK(udev_device_get_devnum(nullptr) == 0);
  CHECK(udev_device_get_udev(nullptr) == nullptr);
  CHECK(udev_device_get_is_initialized(nullptr) == 0);
  CHECK(udev_device_get_properties_list_entry(nullptr) == nullptr);
}

void TestTheLastUnrefFreesTheDeviceAndEarlierOnesDoNot(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  udev_device *device = session.OpenRaw(kMouseNode);
  CHECK(udev_device_ref(device) == device);
  // libudev gives null from every unref, a referenced device included.
  CHECK(udev_device_unref(device) == nullptr);
  CHECK(Text(udev_device_get_sysname(device)) == "event1");
  CHECK(udev_device_unref(device) == nullptr);
}

void TestNoDeviceHasReferences() {
  CHECK(udev_device_ref(nullptr) == nullptr);
  CHECK(udev_device_unref(nullptr) == nullptr);
}

void TestADeviceKeepsItsContextAlive(const Tree &tree) {
  AddMouse(tree);
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_device *device = udev_device_new_from_syspath(
      context, (tree.Root() + "/" + std::string(kMouse)).c_str());
  CHECK(udev_unref(context) == context);  // the device still holds it
  CHECK(Text(udev_device_get_sysname(device)) == "input1");
  CHECK(udev_device_get_udev(device) == context);
  udev_device_unref(device);
}

void TestTheParentIsGivenWithoutAReferenceAndFreedWithItsChild(
    const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open(kMouseNode);
  udev_device *parent = udev_device_get_parent(device);
  CHECK(parent != nullptr);
  CHECK(Text(udev_device_get_sysname(parent)) == "input1");
  CHECK(udev_device_get_parent(device) == parent);
}

void TestAParentTheCallerReferencedOutlivesItsChild(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  udev_device *device = session.OpenRaw(kMouseNode);
  udev_device *parent = udev_device_ref(udev_device_get_parent(device));
  udev_device_unref(device);
  CHECK(Text(udev_device_get_sysname(parent)) == "input1");
  udev_device_unref(parent);
}

void TestADeviceWithoutAParentFailsWithEnoent(const Tree &tree) {
  tree.File("devices/a/uevent", "x=1\n");
  const Session session(tree);
  const ScopedDevice device = session.Open("devices/a");
  CHECK(NullSetsErrno([&] { return udev_device_get_parent(device); }) ==
        ENOENT);
  CHECK(NullSetsErrno([&] { return udev_device_get_parent(device); }) ==
        ENOENT);
  CHECK(NullSetsErrno([&] { return udev_device_get_parent(nullptr); }) ==
        EINVAL);
}

// Four devices in a chain: pci, then usb_device, usb_interface, input.
void AddChain(const Tree &tree) {
  tree.File("devices/a/uevent", "x=1\n");
  tree.Link("devices/a/subsystem", "../../bus/pci");
  tree.File("devices/a/b/uevent", "DEVTYPE=usb_device\n");
  tree.Link("devices/a/b/subsystem", "../../../bus/usb");
  tree.File("devices/a/b/c/uevent", "DEVTYPE=usb_interface\n");
  tree.Link("devices/a/b/c/subsystem", "../../../../bus/usb");
  tree.File("devices/a/b/c/d/uevent", "x=1\n");
  tree.Link("devices/a/b/c/d/subsystem", "../../../../../class/input");
}

void TestTheParentWithASubsystemAndDevtypeIsFoundUpTheChain(const Tree &tree) {
  AddChain(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open("devices/a/b/c/d");
  udev_device *found = udev_device_get_parent_with_subsystem_devtype(
      device, "usb", "usb_device");
  CHECK(found != nullptr);
  CHECK(Text(udev_device_get_sysname(found)) == "b");
  found = udev_device_get_parent_with_subsystem_devtype(device, "usb", nullptr);
  CHECK(found != nullptr);
  CHECK(Text(udev_device_get_sysname(found)) == "c");
  found = udev_device_get_parent_with_subsystem_devtype(device, "pci", nullptr);
  CHECK(found != nullptr);
  CHECK(Text(udev_device_get_sysname(found)) == "a");
}

void TestNoMatchingParentFailsWithEnoent(const Tree &tree) {
  AddChain(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open("devices/a/b/c/d");
  CHECK(NullSetsErrno([&] {
          return udev_device_get_parent_with_subsystem_devtype(device, "usb",
                                                               "hub");
        }) == ENOENT);
  CHECK(NullSetsErrno([&] {
          return udev_device_get_parent_with_subsystem_devtype(device, "net",
                                                               nullptr);
        }) == ENOENT);
}

void TestAParentLookupNeedsADeviceAndASubsystem(const Tree &tree) {
  AddChain(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open("devices/a/b/c/d");
  CHECK(NullSetsErrno([&] {
          return udev_device_get_parent_with_subsystem_devtype(device, nullptr,
                                                               "x");
        }) == EINVAL);
  CHECK(NullSetsErrno([&] {
          return udev_device_get_parent_with_subsystem_devtype(nullptr, "usb",
                                                               nullptr);
        }) == EINVAL);
}

void TestAPropertyValueIsLookedUpByName(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open(kMouseNode);
  CHECK(Text(udev_device_get_property_value(device, "DEVNAME")) ==
        "/dev/input/event1");
  CHECK(Text(udev_device_get_property_value(device, "ID_INPUT_MOUSE")) == "1");
  CHECK(udev_device_get_property_value(device, "NONE") == nullptr);
  CHECK(udev_device_get_property_value(device, nullptr) == nullptr);
}

void TestAnAttributeIsReadAndKeepsItsPointer(const Tree &tree) {
  AddMouse(tree);
  tree.File(std::string(kMouse) + "/name", "Mouse\n");
  const Session session(tree);
  const ScopedDevice device = session.Open(kMouse);
  const char *first = udev_device_get_sysattr_value(device, "name");
  CHECK(first != nullptr);
  CHECK(Text(first) == "Mouse");
  CHECK(udev_device_get_sysattr_value(device, "name") == first);
}

void TestAnAttributeThatCannotBeReadFailsWithItsErrno(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open(kMouse);
  CHECK(NullSetsErrno([&] {
          return udev_device_get_sysattr_value(device, "none");
        }) == ENOENT);
  CHECK(NullSetsErrno([&] {
          return udev_device_get_sysattr_value(device, nullptr);
        }) == EINVAL);
  CHECK(NullSetsErrno([&] {
          return udev_device_get_sysattr_value(nullptr, "name");
        }) == EINVAL);
}

void TestAnAttributeThePeerCannotReadFailsWithEacces(const Tree &tree) {
  AddMouseWithUnreadableSerial(tree);
  const std::string root = tree.Root();
  CHECK(AsNobody([&root] {
    udev *context = MakeContext(root, "/dev");
    const std::string path = root + "/" + std::string(kMouse);
    udev_device *device = udev_device_new_from_syspath(context, path.c_str());
    errno = 0;
    const bool refused =
        udev_device_get_sysattr_value(device, "product_serial") == nullptr &&
        errno == EACCES;
    const char *name = udev_device_get_sysattr_value(device, "name");
    const bool read = name != nullptr && std::string_view(name) == "Mouse";
    udev_device_unref(device);
    udev_unref(context);
    return refused && read;
  }));
}

}  // namespace

int main(int argc, char *argv[]) {
  TestEveryStringGetterGivesNothingForNoDevice();
  TestEveryOtherGetterGivesNothingForNoDevice();
  TestNoDeviceHasReferences();
  solibre::udev::RunTreeCases(
      argc, argv,
      {
          TestADeviceReportsItsFields,
          TestADeviceWithoutDevnameHasNoDevnodeOrNumber,
          TestADeviceIsFoundByItsNumber,
          TestADeviceThatIsNotThereFailsWithEnodev,
          TestAPathOutsideTheRootFailsWithEinval,
          TestNullArgumentsFailWithEinval,
          TestTheLastUnrefFreesTheDeviceAndEarlierOnesDoNot,
          TestADeviceKeepsItsContextAlive,
          TestTheParentIsGivenWithoutAReferenceAndFreedWithItsChild,
          TestAParentTheCallerReferencedOutlivesItsChild,
          TestADeviceWithoutAParentFailsWithEnoent,
          TestTheParentWithASubsystemAndDevtypeIsFoundUpTheChain,
          TestNoMatchingParentFailsWithEnoent,
          TestAParentLookupNeedsADeviceAndASubsystem,
          TestAPropertyValueIsLookedUpByName,
          TestAnAttributeIsReadAndKeepsItsPointer,
          TestAnAttributeThatCannotBeReadFailsWithItsErrno,
          TestAnAttributeThePeerCannotReadFailsWithEacces,
      });
  return check_status();
}
