// Covers: gui-toolchain R29, R30, R31
//
// The lines gui-check prints, the event-number order of devices, and the
// event device predicate.
#include <expected>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/lines.h"
#include "core/values.h"

namespace {

using solibre::gui_check::CaseLine;
using solibre::gui_check::CaseOutcome;
using solibre::gui_check::DeviceLine;
using solibre::gui_check::Glyph;
using solibre::gui_check::GlyphLine;
using solibre::gui_check::InputDevice;
using solibre::gui_check::IsEventDevice;
using solibre::gui_check::LibinputMessageLine;
using solibre::gui_check::SortByEventNumber;

InputDevice Device(const std::string &sysname, const std::string &name) {
  InputDevice device;
  device.sysname = sysname;
  device.name = name;
  return device;
}

void TestDeviceLineWithOneCapability() {
  InputDevice device = Device("event1", "AT Translated Set 2 keyboard");
  device.keyboard = true;
  CHECK(DeviceLine(device) == "event1: AT Translated Set 2 keyboard: keyboard");
}

void TestDeviceLineWithNoCapability() {
  CHECK(DeviceLine(Device("event3", "Lid")) == "event3: Lid: none");
}

void TestDeviceLineListsCapabilitiesInOrder() {
  InputDevice device = Device("event9", "Everything");
  device.switch_device = true;
  device.gesture = true;
  device.tablet_pad = true;
  device.tablet_tool = true;
  device.touch = true;
  device.pointer = true;
  device.keyboard = true;
  CHECK(DeviceLine(device) ==
        "event9: Everything: keyboard,pointer,touch,tablet-tool,"
        "tablet-pad,gesture,switch");
}

void TestDeviceLineNamesEachCapabilityAlone() {
  InputDevice pointer = Device("e", "n");
  pointer.pointer = true;
  CHECK(DeviceLine(pointer) == "e: n: pointer");
  InputDevice touch = Device("e", "n");
  touch.touch = true;
  CHECK(DeviceLine(touch) == "e: n: touch");
  InputDevice tool = Device("e", "n");
  tool.tablet_tool = true;
  CHECK(DeviceLine(tool) == "e: n: tablet-tool");
  InputDevice pad = Device("e", "n");
  pad.tablet_pad = true;
  CHECK(DeviceLine(pad) == "e: n: tablet-pad");
  InputDevice gesture = Device("e", "n");
  gesture.gesture = true;
  CHECK(DeviceLine(gesture) == "e: n: gesture");
  InputDevice lid = Device("e", "n");
  lid.switch_device = true;
  CHECK(DeviceLine(lid) == "e: n: switch");
}

void TestGlyphLine() {
  const Glyph glyph{.id = 36,
                    .cluster = 0,
                    .x_advance = 653,
                    .y_advance = 0,
                    .x_offset = -12,
                    .y_offset = 7};
  CHECK(GlyphLine(glyph) == "36 0 653 0 -12 7");
}

void TestCaseLine() {
  const CaseOutcome ok;
  const CaseOutcome failed = std::unexpected("timed out waiting for add");
  CHECK(CaseLine("c++ runtime", ok) == "gui-check: c++ runtime: ok");
  CHECK(CaseLine("libinput sees hotplug", failed) ==
        "gui-check: libinput sees hotplug: failed (timed out waiting for "
        "add)");
}

std::string Names(const std::vector<InputDevice> &devices) {
  std::string names;
  for (const InputDevice &device : devices) {
    names += device.sysname + " ";
  }
  return names;
}

void TestSortByEventNumber() {
  std::vector<InputDevice> devices = {
      Device("event10", ""), Device("event2", ""), Device("event0", ""),
      Device("event1", "")};
  SortByEventNumber(devices);
  CHECK(Names(devices) == "event0 event1 event2 event10 ");
}

void TestSortOrdersNumbersOfTheSameLength() {
  std::vector<InputDevice> devices = {
      Device("event3", ""), Device("event1", ""), Device("event2", "")};
  SortByEventNumber(devices);
  CHECK(Names(devices) == "event1 event2 event3 ");
}

void TestSortPutsOthersLastByName() {
  std::vector<InputDevice> devices = {Device("mouse1", ""),
                                      Device("event5", ""), Device("event", ""),
                                      Device("event3", "")};
  SortByEventNumber(devices);
  CHECK(Names(devices) == "event3 event5 event mouse1 ");
}

void TestSortHandlesNumbersBeyondAnInteger() {
  std::vector<InputDevice> devices = {
      Device("event99999999999999999999999", ""), Device("event7", "")};
  SortByEventNumber(devices);
  CHECK(Names(devices) == "event7 event99999999999999999999999 ");
}

void TestSortKeepsEqualNumbersByName() {
  std::vector<InputDevice> devices = {
      Device("event01", ""), Device("event1", ""), Device("event001", "")};
  SortByEventNumber(devices);
  CHECK(Names(devices) == "event001 event01 event1 ");
}

void TestIsEventDevice() {
  CHECK(IsEventDevice("event0"));
  CHECK(IsEventDevice("event12"));
  CHECK(!IsEventDevice("event"));
  CHECK(!IsEventDevice("event1x"));
  CHECK(!IsEventDevice("event-1"));
  CHECK(!IsEventDevice("mouse0"));
  CHECK(!IsEventDevice("xevent1"));
  CHECK(!IsEventDevice(""));
}

void TestDeviceNameEscapesControlBytes() {
  InputDevice device = Device("event4", "evil\x1b[31m\x7f\n\x01 name");
  device.pointer = true;
  CHECK(DeviceLine(device) ==
        R"(event4: evil\x1b[31m\x7f\x0a\x01 name: pointer)");
}

void TestDeviceNameKeepsPrintableAndHighBytes() {
  const InputDevice device = Device("event4", "Caf\xc3\xa9 ~ \x20\\");
  CHECK(DeviceLine(device) == "event4: Caf\xc3\xa9 ~ \x20\\: none");
}

void TestMessageLineDropsOneFinalNewline() {
  CHECK(LibinputMessageLine("event3 - bad thing\n") ==
        "gui-check: libinput: event3 - bad thing");
  CHECK(LibinputMessageLine("no newline") == "gui-check: libinput: no newline");
  CHECK(LibinputMessageLine("\n") == "gui-check: libinput: ");
  CHECK(LibinputMessageLine("") == "gui-check: libinput: ");
  CHECK(LibinputMessageLine("two\n\n") == R"(gui-check: libinput: two\x0a)");
}

void TestMessageLineEscapesTheRest() {
  CHECK(LibinputMessageLine("a\nb\x7f\x1b[2J\n") ==
        R"(gui-check: libinput: a\x0ab\x7f\x1b[2J)");
  CHECK(LibinputMessageLine("tab\there\n") ==
        R"(gui-check: libinput: tab\x09here)");
}

}  // namespace

int main() {
  TestDeviceLineWithOneCapability();
  TestDeviceLineWithNoCapability();
  TestDeviceLineListsCapabilitiesInOrder();
  TestDeviceLineNamesEachCapabilityAlone();
  TestGlyphLine();
  TestCaseLine();
  TestSortByEventNumber();
  TestSortOrdersNumbersOfTheSameLength();
  TestSortPutsOthersLastByName();
  TestSortHandlesNumbersBeyondAnInteger();
  TestSortKeepsEqualNumbersByName();
  TestIsEventDevice();
  TestDeviceNameEscapesControlBytes();
  TestDeviceNameKeepsPrintableAndHighBytes();
  TestMessageLineDropsOneFinalNewline();
  TestMessageLineEscapesTheRest();
  return check_status();
}
