// Covers: gui-toolchain R17, R22, R27
//
// The enumerate functions, through libudev.h, over fake trees: the matches,
// the sorted list a scan makes and a rescan replaces, and the failures.
#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include "../../support/check.h"
#include "../fake_tree.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

namespace fs = std::filesystem;

using solibre::udev::MakeContext;
using solibre::udev::Tree;

// A device in the tree: a folder with a uevent file and a subsystem link.
void AddDevice(const Tree &tree, const std::string &relative,
               const std::string &subsystem) {
  tree.File(relative + "/uevent", "x=1\n");
  tree.Link(relative + "/subsystem", "../../../class/" + subsystem);
}

// The scanned syspaths, relative to the tree's root and joined by spaces.
std::string Listed(const Tree &tree, udev_enumerate *enumerate) {
  std::string text;
  udev_list_entry *entry = nullptr;
  udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(enumerate)) {
    const std::string syspath = udev_list_entry_get_name(entry);
    text += (text.empty() ? "" : " ") + syspath.substr(tree.Root().size() + 1);
  }
  return text;
}

void TestNothingIsListedBeforeAScan(const Tree &tree) {
  AddDevice(tree, "devices/a", "x");
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_enumerate *enumerate = udev_enumerate_new(context);
  CHECK(enumerate != nullptr);
  CHECK(udev_enumerate_get_list_entry(enumerate) == nullptr);
  CHECK(udev_enumerate_unref(enumerate) == nullptr);
  udev_unref(context);
}

void TestAScanListsEveryDeviceInSyspathOrder(const Tree &tree) {
  AddDevice(tree, "devices/b", "x");
  AddDevice(tree, "devices/a", "x");
  AddDevice(tree, "devices/a/z", "x");
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_enumerate *enumerate = udev_enumerate_new(context);
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/a devices/a/z devices/b");
  udev_enumerate_unref(enumerate);
  udev_unref(context);
}

void TestTheMatchesNarrowTheScan(const Tree &tree) {
  AddDevice(tree, "devices/event0", "input");
  AddDevice(tree, "devices/event1", "block");
  AddDevice(tree, "devices/mouse0", "input");
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_enumerate *enumerate = udev_enumerate_new(context);
  CHECK(udev_enumerate_add_match_subsystem(enumerate, "input") == 0);
  CHECK(udev_enumerate_add_match_sysname(enumerate, "event*") == 0);
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/event0");
  udev_enumerate_unref(enumerate);
  udev_unref(context);
}

void TestARescanReplacesTheList(const Tree &tree) {
  AddDevice(tree, "devices/a", "x");
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_enumerate *enumerate = udev_enumerate_new(context);
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/a");
  AddDevice(tree, "devices/b", "x");
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/a devices/b");
  udev_enumerate_unref(enumerate);
  udev_unref(context);
}

void TestAScanWithNoDevicesFolderFailsWithItsErrno(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_enumerate *enumerate = udev_enumerate_new(context);
  CHECK(udev_enumerate_scan_devices(enumerate) == -ENOENT);
  CHECK(udev_enumerate_get_list_entry(enumerate) == nullptr);
  udev_enumerate_unref(enumerate);
  udev_unref(context);
}

void TestAnEnumerationKeepsItsContextAlive(const Tree &tree) {
  AddDevice(tree, "devices/a", "x");
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_enumerate *enumerate = udev_enumerate_new(context);
  CHECK(udev_unref(context) == context);  // the enumeration still holds it
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/a");
  udev_enumerate_unref(enumerate);
}

void TestNoEnumerationFails() {
  errno = 0;
  CHECK(udev_enumerate_new(nullptr) == nullptr);
  CHECK(errno == EINVAL);
  CHECK(udev_enumerate_unref(nullptr) == nullptr);
  CHECK(udev_enumerate_add_match_subsystem(nullptr, "x") == -EINVAL);
  CHECK(udev_enumerate_add_match_sysname(nullptr, "x") == -EINVAL);
  CHECK(udev_enumerate_scan_devices(nullptr) == -EINVAL);
  CHECK(udev_enumerate_get_list_entry(nullptr) == nullptr);
}

void TestNoMatchStringFails(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_enumerate *enumerate = udev_enumerate_new(context);
  CHECK(udev_enumerate_add_match_subsystem(enumerate, nullptr) == -EINVAL);
  CHECK(udev_enumerate_add_match_sysname(enumerate, nullptr) == -EINVAL);
  udev_enumerate_unref(enumerate);
  udev_unref(context);
}

}  // namespace

int main(int argc, char *argv[]) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const std::string scratch =
      arguments.size() > 1 ? arguments[1] : fs::temp_directory_path().string();
  std::error_code error;
  fs::create_directories(scratch, error);
  TestNoEnumerationFails();
  const std::vector<void (*)(const Tree &)> cases = {
      TestNothingIsListedBeforeAScan,
      TestAScanListsEveryDeviceInSyspathOrder,
      TestTheMatchesNarrowTheScan,
      TestARescanReplacesTheList,
      TestAScanWithNoDevicesFolderFailsWithItsErrno,
      TestAnEnumerationKeepsItsContextAlive,
      TestNoMatchStringFails,
  };
  for (const auto test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
  return check_status();
}
