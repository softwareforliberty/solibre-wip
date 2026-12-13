// Covers: gui-toolchain R31
//
// The lines a child process sends its parent: a device listing and a hotplug
// report.
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/report.h"
#include "core/values.h"

namespace {

using solibre::gui_check::ApplyHotplugLine;
using solibre::gui_check::FormatAdd;
using solibre::gui_check::FormatListedDevice;
using solibre::gui_check::FormatReceiving;
using solibre::gui_check::FormatRemove;
using solibre::gui_check::HotplugReport;
using solibre::gui_check::ListedDevice;
using solibre::gui_check::ParseListedDevice;

void TestListedDeviceFormat() {
  const ListedDevice device{.devnode = "/virtual/devices/input/event3",
                            .properties = {"ID_INPUT=1", "ID_INPUT_KEY=1"}};
  CHECK(FormatListedDevice(device) ==
        "device /virtual/devices/input/event3 ID_INPUT=1 ID_INPUT_KEY=1");
  const ListedDevice bare{.devnode = "/d/event0", .properties = {}};
  CHECK(FormatListedDevice(bare) == "device /d/event0");
}

// The device a line parses to, or one with the devnode "<unparsed>".
ListedDevice Parsed(const std::string &line) {
  auto parsed = ParseListedDevice(line);
  return parsed.has_value()
             ? *parsed
             : ListedDevice{.devnode = "<unparsed>", .properties = {}};
}

void TestListedDeviceRoundTrip() {
  const ListedDevice device{.devnode = "/d/event3",
                            .properties = {"ID_INPUT=1", "ID_INPUT_MOUSE=1"}};
  const ListedDevice back = Parsed(FormatListedDevice(device));
  CHECK(back.devnode == device.devnode);
  CHECK(back.properties == device.properties);
  const ListedDevice bare = Parsed("device /d/event0");
  CHECK(bare.devnode == "/d/event0");
  CHECK(bare.properties.empty());
}

void TestListedDeviceRejectsOtherLines() {
  const auto other = ParseListedDevice("add /x 1 name");
  CHECK(!other.has_value());
  if (!other.has_value()) {
    CHECK(other.error() == "not a device line");
  }
  CHECK(!ParseListedDevice("").has_value());
  CHECK(!ParseListedDevice("device").has_value());
  CHECK(!ParseListedDevice("device ").has_value());
}

void TestHotplugFormats() {
  CHECK(FormatReceiving() == "receiving");
  CHECK(FormatAdd("/s/event9", true, "gui-check keyboard") ==
        "add /s/event9 1 gui-check keyboard");
  CHECK(FormatAdd("/s/event9", false, "x") == "add /s/event9 0 x");
  CHECK(FormatRemove("/s/event9") == "remove /s/event9");
}

void TestHotplugLinesBuildTheReport() {
  HotplugReport report;
  CHECK(ApplyHotplugLine(FormatReceiving(), report));
  CHECK(ApplyHotplugLine(FormatAdd("/s/event9", true, "gui-check keyboard"),
                         report));
  CHECK(ApplyHotplugLine(FormatRemove("/s/event9"), report));
  CHECK(report.receiving);
  CHECK(report.added_syspath == "/s/event9");
  CHECK(report.added_is_keyboard);
  CHECK(report.added_parent_name == "gui-check keyboard");
  CHECK(report.removed_syspath == "/s/event9");
}

void TestAddOfANonKeyboard() {
  HotplugReport report;
  CHECK(
      ApplyHotplugLine(FormatAdd("/s/event2", false, "Power Button"), report));
  CHECK(!report.added_is_keyboard);
  CHECK(report.added_parent_name == "Power Button");
}

void TestAParentNameWithControlBytesStaysOnOneLine() {
  const std::string line =
      FormatAdd("/s/event9", true, "x\nremove /s/event9\x1b[2J");
  CHECK(line.find('\n') == std::string::npos);
  CHECK(line.find('\x1b') == std::string::npos);
  HotplugReport report;
  CHECK(ApplyHotplugLine(line, report));
  CHECK(report.removed_syspath.empty());
  CHECK(report.added_parent_name == "x\\x0aremove /s/event9\\x1b[2J");
}

bool Untouched(const HotplugReport &report) {
  return report.added_syspath.empty() && report.added_parent_name.empty() &&
         report.removed_syspath.empty() && !report.receiving;
}

void TestUnknownAndMalformedLinesChangeNothing() {
  const std::vector<std::string> lines = {"",
                                          "bogus",
                                          "add",
                                          "add /s/event9",
                                          "add /s/event9 1",
                                          "add /s/event9 2 name",
                                          "add /s/event9 1name",
                                          "remove",
                                          "remove ",
                                          "receiving now"};
  for (const std::string &line : lines) {
    HotplugReport report;
    CHECK(!ApplyHotplugLine(line, report));
    CHECK(Untouched(report));
  }
}

}  // namespace

int main() {
  TestListedDeviceFormat();
  TestListedDeviceRoundTrip();
  TestListedDeviceRejectsOtherLines();
  TestHotplugFormats();
  TestHotplugLinesBuildTheReport();
  TestAddOfANonKeyboard();
  TestAParentNameWithControlBytesStaysOnOneLine();
  TestUnknownAndMalformedLinesChangeNothing();
  return check_status();
}
