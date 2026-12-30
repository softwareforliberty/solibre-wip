// Covers: display-core R4, R10
//
// Which devices are screens and event devices, the number in a screen's name,
// and the order the core tries screens in.
#include "shared/devices.h"

#include <climits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"

// The values below are the spec's own: byte offsets and sizes, modes and
// flags.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::IsEventDevice;
using solibre::display::IsScreenDevice;
using solibre::display::OrderScreens;
using solibre::display::ScreenDevice;
using solibre::display::ScreenNumber;

void ExpectScreen(std::string_view subsystem, std::string_view sysname,
                  bool expected) {
  CHECK(IsScreenDevice(subsystem, sysname) == expected);
}

void ExpectEvent(std::string_view subsystem, std::string_view sysname,
                 bool expected) {
  CHECK(IsEventDevice(subsystem, sysname) == expected);
}

void TestScreensAreDrmCardsWithDigits() {
  ExpectScreen("drm", "card0", true);
  ExpectScreen("drm", "card12", true);
  ExpectScreen("drm", "card007", true);
}

void TestOtherDrmNodesAndNamesAreNotScreens() {
  ExpectScreen("drm", "card", false);
  ExpectScreen("drm", "card0x", false);
  ExpectScreen("drm", "card0-HDMI-A-1", false);
  ExpectScreen("drm", "renderD128", false);
  ExpectScreen("drm", "controlD64", false);
  ExpectScreen("drm", "Card0", false);
  ExpectScreen("drm", "xcard0", false);
  ExpectScreen("drm", "", false);
}

void TestScreensNeedTheDrmSubsystem() {
  ExpectScreen("input", "card0", false);
  ExpectScreen("drmx", "card0", false);
  ExpectScreen("", "card0", false);
}

void TestEventDevicesAreInputEventsWithDigits() {
  ExpectEvent("input", "event0", true);
  ExpectEvent("input", "event12", true);
}

void TestOtherInputNodesAreNotEventDevices() {
  ExpectEvent("input", "event", false);
  ExpectEvent("input", "event0a", false);
  ExpectEvent("input", "mouse0", false);
  ExpectEvent("input", "mice", false);
  ExpectEvent("input", "js0", false);
  ExpectEvent("input", "input3", false);
  ExpectEvent("input", "", false);
}

void TestEventDevicesNeedTheInputSubsystem() {
  ExpectEvent("drm", "event0", false);
  ExpectEvent("", "event0", false);
}

void ExpectNumber(std::string_view sysname, std::optional<unsigned> expected) {
  CHECK(ScreenNumber(sysname) == expected);
}

void TestScreenNumberReadsTheDigits() {
  ExpectNumber("card0", 0U);
  ExpectNumber("card7", 7U);
  ExpectNumber("card10", 10U);
  ExpectNumber("card007", 7U);
}

void TestScreenNumberRefusesOtherNames() {
  ExpectNumber("", std::nullopt);
  ExpectNumber("card", std::nullopt);
  ExpectNumber("cardx", std::nullopt);
  ExpectNumber("card1x", std::nullopt);
  ExpectNumber("renderD128", std::nullopt);
  ExpectNumber("event1", std::nullopt);
}

void TestScreenNumberSaturates() {
  ExpectNumber("card4294967295", UINT_MAX);
  ExpectNumber("card4294967296", UINT_MAX);
  ExpectNumber("card99999999999999999999999", UINT_MAX);
}

std::string Names(const std::vector<ScreenDevice> &screens) {
  std::string out;
  for (const ScreenDevice &screen : screens) {
    out += out.empty() ? "" : " ";
    out += screen.sysname + "=" + screen.devnode;
  }
  return out;
}

void ExpectOrder(std::vector<ScreenDevice> screens,
                 const std::string &expected) {
  const std::string actual = Names(OrderScreens(std::move(screens)));
  CHECK(actual == expected);
}

void TestScreensComeInCardNumberOrder() {
  ExpectOrder({{.sysname = "card2", .devnode = "b"},
               {.sysname = "card0", .devnode = "a"},
               {.sysname = "card1", .devnode = "c"}},
              "card0=a card1=c card2=b");
}

void TestScreensAreOrderedByNumberNotByName() {
  ExpectOrder({{.sysname = "card10", .devnode = "x"},
               {.sysname = "card9", .devnode = "y"},
               {.sysname = "card100", .devnode = "z"}},
              "card9=y card10=x card100=z");
}

void TestNamesThatAreNotScreensAreLeftOut() {
  ExpectOrder({{.sysname = "renderD128", .devnode = "r"},
               {.sysname = "card1", .devnode = "a"},
               {.sysname = "card", .devnode = "n"}},
              "card1=a");
  ExpectOrder({}, "");
}

void TestScreensOfOneNumberKeepTheirOrder() {
  ExpectOrder({{.sysname = "card01", .devnode = "p"},
               {.sysname = "card1", .devnode = "q"},
               {.sysname = "card0", .devnode = "r"}},
              "card0=r card01=p card1=q");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestScreensAreDrmCardsWithDigits();
  TestOtherDrmNodesAndNamesAreNotScreens();
  TestScreensNeedTheDrmSubsystem();
  TestEventDevicesAreInputEventsWithDigits();
  TestOtherInputNodesAreNotEventDevices();
  TestEventDevicesNeedTheInputSubsystem();
  TestScreenNumberReadsTheDigits();
  TestScreenNumberRefusesOtherNames();
  TestScreenNumberSaturates();
  TestScreensComeInCardNumberOrder();
  TestScreensAreOrderedByNumberNotByName();
  TestNamesThatAreNotScreensAreLeftOut();
  TestScreensOfOneNumberKeepTheirOrder();
  return check_status();
}
