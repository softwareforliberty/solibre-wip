// Covers: gui-toolchain R17, R22, R27
//
// The enumerate functions, through libudev.h, over fake trees: the matches,
// the sorted list a scan makes and a rescan replaces, and the failures.
#include <cerrno>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../api_support.h"
#include "../fake_tree.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

using solibre::udev::AddDevice;
using solibre::udev::MakeContext;
using solibre::udev::NullSetsErrno;
using solibre::udev::Session;
using solibre::udev::Tree;

// An enumeration over a context on the tree, released with the case.
class Enumeration {
 public:
  explicit Enumeration(const Tree &tree)
      : session_(tree), enumerate_(udev_enumerate_new(session_.Context())) {}
  ~Enumeration() { udev_enumerate_unref(enumerate_); }
  Enumeration(const Enumeration &) = delete;
  Enumeration &operator=(const Enumeration &) = delete;
  Enumeration(Enumeration &&) = delete;
  Enumeration &operator=(Enumeration &&) = delete;

  // Every libudev function takes the enumeration through this conversion.
  // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions)
  operator udev_enumerate *() const { return enumerate_; }

 private:
  Session session_;
  udev_enumerate *enumerate_;
};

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
  const Enumeration enumerate(tree);
  CHECK(udev_enumerate_get_list_entry(enumerate) == nullptr);
}

void TestAScanListsEveryDeviceInSyspathOrder(const Tree &tree) {
  AddDevice(tree, "devices/b", "x");
  AddDevice(tree, "devices/a", "x");
  AddDevice(tree, "devices/a/z", "x");
  const Enumeration enumerate(tree);
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/a devices/a/z devices/b");
}

void TestAScannedEntryHasANameAndNoValue(const Tree &tree) {
  AddDevice(tree, "devices/a", "x");
  const Enumeration enumerate(tree);
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  udev_list_entry *first = udev_enumerate_get_list_entry(enumerate);
  CHECK(first != nullptr);
  CHECK(udev_list_entry_get_value(first) == nullptr);
}

void TestTheMatchesNarrowTheScan(const Tree &tree) {
  AddDevice(tree, "devices/event0", "input");
  AddDevice(tree, "devices/event1", "block");
  AddDevice(tree, "devices/mouse0", "input");
  const Enumeration enumerate(tree);
  CHECK(udev_enumerate_add_match_subsystem(enumerate, "input") == 0);
  CHECK(udev_enumerate_add_match_sysname(enumerate, "event*") == 0);
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/event0");
}

void TestARescanReplacesTheList(const Tree &tree) {
  AddDevice(tree, "devices/a", "x");
  const Enumeration enumerate(tree);
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/a");
  AddDevice(tree, "devices/b", "x");
  CHECK(udev_enumerate_scan_devices(enumerate) == 0);
  CHECK(Listed(tree, enumerate) == "devices/a devices/b");
}

void TestAScanWithNoDevicesFolderFailsWithItsErrno(const Tree &tree) {
  const Enumeration enumerate(tree);
  CHECK(udev_enumerate_scan_devices(enumerate) == -ENOENT);
  CHECK(udev_enumerate_get_list_entry(enumerate) == nullptr);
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
  CHECK(NullSetsErrno([&] { return udev_enumerate_new(nullptr); }) == EINVAL);
  CHECK(udev_enumerate_unref(nullptr) == nullptr);
  CHECK(udev_enumerate_add_match_subsystem(nullptr, "x") == -EINVAL);
  CHECK(udev_enumerate_add_match_sysname(nullptr, "x") == -EINVAL);
  CHECK(udev_enumerate_scan_devices(nullptr) == -EINVAL);
  CHECK(udev_enumerate_get_list_entry(nullptr) == nullptr);
}

void TestNoMatchStringFails(const Tree &tree) {
  const Enumeration enumerate(tree);
  CHECK(udev_enumerate_add_match_subsystem(enumerate, nullptr) == -EINVAL);
  CHECK(udev_enumerate_add_match_sysname(enumerate, nullptr) == -EINVAL);
}

}  // namespace

int main(int argc, char *argv[]) {
  TestNoEnumerationFails();
  solibre::udev::RunTreeCases(argc, argv,
                              {
                                  TestNothingIsListedBeforeAScan,
                                  TestAScanListsEveryDeviceInSyspathOrder,
                                  TestAScannedEntryHasANameAndNoValue,
                                  TestTheMatchesNarrowTheScan,
                                  TestARescanReplacesTheList,
                                  TestAScanWithNoDevicesFolderFailsWithItsErrno,
                                  TestAnEnumerationKeepsItsContextAlive,
                                  TestNoMatchStringFails,
                              });
  return check_status();
}
