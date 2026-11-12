// Covers: gui-toolchain R17, R20, R27
//
// The list entry functions, through libudev.h, over the property list of a
// device: the names, values and order of the entries, and the walk to the end.
#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include "../../support/check.h"
#include "../c_text.h"
#include "../fake_mouse.h"
#include "../fake_tree.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

namespace fs = std::filesystem;

using solibre::udev::AddMouse;
using solibre::udev::kMouse;
using solibre::udev::MakeContext;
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
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_device *device = udev_device_new_from_syspath(
      context, (tree.Root() + "/" + std::string(kMouse)).c_str());
  CHECK(device != nullptr);
  const std::vector<std::string> expected = {
      "PRODUCT=11/2/6/0",
      "NAME=\"Mouse\"",
      "DEVPATH=/devices/virtual/input/input1",
      "SUBSYSTEM=input",
      "ID_INPUT=1",
      "ID_INPUT_MOUSE=1"};
  CHECK(Entries(udev_device_get_properties_list_entry(device)) == expected);
  udev_device_unref(device);
  udev_unref(context);
}

void TestAnEntryGivesItsNameAndValue(const Tree &tree) {
  AddMouse(tree);
  udev *context = MakeContext(tree.Root(), "/dev");
  udev_device *device = udev_device_new_from_syspath(
      context, (tree.Root() + "/" + std::string(kMouse)).c_str());
  udev_list_entry *first = udev_device_get_properties_list_entry(device);
  CHECK(first != nullptr);
  CHECK(Text(udev_list_entry_get_name(first)) == "PRODUCT");
  CHECK(Text(udev_list_entry_get_value(first)) == "11/2/6/0");
  udev_device_unref(device);
  udev_unref(context);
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
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const std::string scratch =
      arguments.size() > 1 ? arguments[1] : fs::temp_directory_path().string();
  std::error_code error;
  fs::create_directories(scratch, error);
  TestNoEntryHasANameOrValueOrNext();
  TestAnEntryWithoutAValueHasNone();
  TestAnEmptyListHasNoFirstEntry();
  TestEntriesLinkToTheOnesAfterThem();
  const std::vector<void (*)(const Tree &)> cases = {
      TestTheEntriesAreWalkedInOrderToTheEnd,
      TestAnEntryGivesItsNameAndValue,
  };
  for (const auto test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
  return check_status();
}
