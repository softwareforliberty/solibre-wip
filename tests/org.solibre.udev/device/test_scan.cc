// Covers: gui-toolchain R22
//
// Enumerating the devices of a fake tree: the sorted syspaths, the matches of
// each kind, and the devices that cannot be read.
#include <cerrno>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "../fake_tree.h"
#include "core/match.h"
#include "device/context.h"
#include "device/scan.h"

namespace {

using solibre::udev::Context;
using solibre::udev::DeviceFilter;
using solibre::udev::ScanDevices;
using solibre::udev::Tree;

// A device in the tree: a folder with a uevent file and a subsystem link.
void AddDevice(const Tree &tree, const std::string &relative,
               const std::string &subsystem) {
  tree.File(relative + "/uevent", "x=1\n");
  tree.Link(relative + "/subsystem", "../../../class/" + subsystem);
}

Context OpenContext(const Tree &tree) {
  auto context = Context::Open(tree.Root(), "/dev");
  CHECK(context.has_value());
  return std::move(*context);
}

// The syspaths a scan gives, relative to the tree's root and joined by spaces,
// or "error N".
std::string Scan(const Tree &tree, const DeviceFilter &filter) {
  const auto found = ScanDevices(OpenContext(tree), filter);
  if (!found.has_value()) {
    return "error " + std::to_string(found.error());
  }
  std::string text;
  for (const std::string &syspath : *found) {
    text += (text.empty() ? "" : " ") + syspath.substr(tree.Root().size() + 1);
  }
  return text;
}

void TestEveryDeviceIsListedInSyspathOrder(const Tree &tree) {
  AddDevice(tree, "devices/b", "x");
  AddDevice(tree, "devices/a", "x");
  AddDevice(tree, "devices/a/z", "x");
  AddDevice(tree, "devices/a-b", "x");
  CHECK(Scan(tree, DeviceFilter()) ==
        "devices/a devices/a-b devices/a/z devices/b");
}

void TestAFolderWithoutUeventIsNotListedButItsChildrenAre(const Tree &tree) {
  tree.Dir("devices/plain");
  AddDevice(tree, "devices/plain/inner", "x");
  CHECK(Scan(tree, DeviceFilter()) == "devices/plain/inner");
}

void TestOnlyDevicesOfAWantedSubsystemAreListed(const Tree &tree) {
  AddDevice(tree, "devices/a", "input");
  AddDevice(tree, "devices/b", "block");
  AddDevice(tree, "devices/c", "tty");
  DeviceFilter filter;
  filter.AddSubsystem("input");
  CHECK(Scan(tree, filter) == "devices/a");
  filter.AddSubsystem("tty");
  CHECK(Scan(tree, filter) == "devices/a devices/c");
}

void TestOnlyDevicesWithAMatchingSysnameAreListed(const Tree &tree) {
  AddDevice(tree, "devices/event0", "input");
  AddDevice(tree, "devices/event1", "input");
  AddDevice(tree, "devices/mouse0", "input");
  DeviceFilter filter;
  filter.AddSysname("event*");
  CHECK(Scan(tree, filter) == "devices/event0 devices/event1");
  filter.AddSysname("mouse?");
  CHECK(Scan(tree, filter) == "devices/event0 devices/event1 devices/mouse0");
}

void TestADeviceMustMatchEachKindThatWasAdded(const Tree &tree) {
  AddDevice(tree, "devices/event0", "input");
  AddDevice(tree, "devices/event1", "block");
  AddDevice(tree, "devices/mouse0", "input");
  DeviceFilter filter;
  filter.AddSubsystem("input");
  filter.AddSysname("event*");
  CHECK(Scan(tree, filter) == "devices/event0");
}

void TestALinkIsNotWalkedSoNoDeviceIsListedTwice(const Tree &tree) {
  AddDevice(tree, "devices/a", "x");
  tree.Link("devices/b", "a");
  tree.Link("devices/a/self", "..");
  CHECK(Scan(tree, DeviceFilter()) == "devices/a");
}

void TestAFolderWhoseUeventCannotBeReadIsLeftOut(const Tree &tree) {
  AddDevice(tree, "devices/a", "x");
  tree.Dir("devices/gone");
  tree.Link("devices/gone/uevent", "nowhere");
  CHECK(Scan(tree, DeviceFilter()) == "devices/a");
}

void TestAMissingDevicesFolderIsAnError(const Tree &tree) {
  tree.Dir("class");
  CHECK(Scan(tree, DeviceFilter()) == "error " + std::to_string(ENOENT));
}

void TestAnEmptyDevicesFolderListsNothing(const Tree &tree) {
  tree.Dir("devices");
  CHECK(Scan(tree, DeviceFilter()).empty());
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
      TestEveryDeviceIsListedInSyspathOrder,
      TestAFolderWithoutUeventIsNotListedButItsChildrenAre,
      TestOnlyDevicesOfAWantedSubsystemAreListed,
      TestOnlyDevicesWithAMatchingSysnameAreListed,
      TestADeviceMustMatchEachKindThatWasAdded,
      TestALinkIsNotWalkedSoNoDeviceIsListedTwice,
      TestAFolderWhoseUeventCannotBeReadIsLeftOut,
      TestAMissingDevicesFolderIsAnError,
      TestAnEmptyDevicesFolderListsNothing,
  };
  for (const auto test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
  return check_status();
}
