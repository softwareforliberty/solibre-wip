// Covers: gui-toolchain R17, R20, R27
//
// The list entry functions, through libudev.h, over the property list of a
// device: the names, values and order of the entries, and the walk to the end.
#include <optional>
#include <string>
#include <vector>

#include "../../support/check.h"
#include "../api_support.h"
#include "../c_text.h"
#include "../fake_mouse.h"
#include "../fake_tree.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

using solibre::udev::AddMouse;
using solibre::udev::kMouse;
using solibre::udev::ScopedDevice;
using solibre::udev::Session;
using solibre::udev::Text;
using solibre::udev::Tree;

// The entries of a device's property list as "name=value" strings.
std::vector<std::string> Entries(udev_list_entry *first) {
  std::vector<std::string> entries;
  udev_list_entry *entry = nullptr;
  udev_list_entry_foreach(entry, first) {
    entries.push_back(std::string(udev_list_entry_get_name(entry)) + "=" +
                      udev_list_entry_get_value(entry));
  }
  return entries;
}

void TestTheEntriesAreWalkedInOrderToTheEnd(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open(kMouse);
  CHECK(device != nullptr);
  const std::vector<std::string> expected = {
      "PRODUCT=11/2/6/0",
      "NAME=\"Mouse\"",
      "DEVPATH=/devices/virtual/input/input1",
      "SUBSYSTEM=input",
      "ID_INPUT=1",
      "ID_INPUT_MOUSE=1"};
  CHECK(Entries(udev_device_get_properties_list_entry(device)) == expected);
}

void TestAnEntryGivesItsNameAndValue(const Tree &tree) {
  AddMouse(tree);
  const Session session(tree);
  const ScopedDevice device = session.Open(kMouse);
  udev_list_entry *first = udev_device_get_properties_list_entry(device);
  CHECK(first != nullptr);
  CHECK(Text(udev_list_entry_get_name(first)) == "PRODUCT");
  CHECK(Text(udev_list_entry_get_value(first)) == "11/2/6/0");
}

void TestNoEntryHasANameOrValueOrNext() {
  CHECK(udev_list_entry_get_next(nullptr) == nullptr);
  CHECK(udev_list_entry_get_name(nullptr) == nullptr);
  CHECK(udev_list_entry_get_value(nullptr) == nullptr);
}

void TestAnEntryWithoutAValueHasNone() {
  udev_list_entry entry{.name = "path", .value = std::nullopt, .next = nullptr};
  CHECK(udev_list_entry_get_value(&entry) == nullptr);
  CHECK(Text(udev_list_entry_get_name(&entry)) == "path");
}

void TestAnEmptyListHasNoFirstEntry() {
  std::vector<udev_list_entry> none;
  CHECK(solibre::udev::FirstEntry(none) == nullptr);
}

void TestEntriesLinkToTheOnesAfterThem() {
  std::vector<udev_list_entry> entries(3);
  solibre::udev::LinkEntries(entries);
  CHECK(solibre::udev::FirstEntry(entries) == entries.data());
  CHECK(entries[0].next == &entries[1]);
  CHECK(entries[1].next == &entries[2]);
  CHECK(entries[2].next == nullptr);
}

}  // namespace

int main(int argc, char *argv[]) {
  TestNoEntryHasANameOrValueOrNext();
  TestAnEntryWithoutAValueHasNone();
  TestAnEmptyListHasNoFirstEntry();
  TestEntriesLinkToTheOnesAfterThem();
  solibre::udev::RunTreeCases(argc, argv,
                              {
                                  TestTheEntriesAreWalkedInOrderToTheEnd,
                                  TestAnEntryGivesItsNameAndValue,
                              });
  return check_status();
}
