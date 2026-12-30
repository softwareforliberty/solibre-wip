// Covers: gui-toolchain R19, R20
//
// A device's devnode, its property list, and its device number.
#include <cstdint>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "core/properties.h"
#include "core/uevent.h"

namespace {

using solibre::udev::DeviceProperties;
using solibre::udev::Devnode;
using solibre::udev::Devnum;
using solibre::udev::Properties;
using solibre::udev::Property;
using solibre::udev::SplitDevnum;

constexpr std::string_view kDevices = "/virtual/devices";

// The names of the properties, in order, with their values, as "N=V ...".
std::string Render(const Properties &properties) {
  std::string text;
  for (const Property &property : properties) {
    if (!text.empty()) {
      text += ' ';
    }
    text += property.name + "=" + property.value;
  }
  return text;
}

void TestTheDevnodeIsTheDeviceRootThenDevname() {
  const Properties uevent = {{.name = "MAJOR", .value = "13"},
                             {.name = "DEVNAME", .value = "input/event1"}};
  const auto node = Devnode(uevent, kDevices);
  CHECK(node.has_value());
  if (node.has_value()) {
    CHECK(*node == "/virtual/devices/input/event1");
  }
}

void TestADeviceWithoutDevnameHasNoDevnode() {
  CHECK(!Devnode({{"MAJOR", "13"}}, kDevices).has_value());
  CHECK(!Devnode({}, kDevices).has_value());
}

void TestAnEmptyDevnameIsNoDevnode() {
  CHECK(!Devnode({{"DEVNAME", ""}}, kDevices).has_value());
}

void TestThePropertiesAreTheUeventWithTheDevnodeAndTheTwoPaths() {
  const Properties uevent = {{.name = "MAJOR", .value = "13"},
                             {.name = "MINOR", .value = "64"},
                             {.name = "DEVNAME", .value = "input/event0"}};
  const Properties properties =
      DeviceProperties(uevent, "/devices/x/event0", "input", kDevices, {});
  CHECK(Render(properties) ==
        "MAJOR=13 MINOR=64 DEVNAME=/virtual/devices/input/event0 "
        "DEVPATH=/devices/x/event0 SUBSYSTEM=input");
}

void TestAMessageWithItsOwnPathsKeepsThem() {
  const Properties message = {{.name = "ACTION", .value = "add"},
                              {.name = "DEVPATH", .value = "/devices/y"},
                              {.name = "SUBSYSTEM", .value = "input"},
                              {.name = "SEQNUM", .value = "9"}};
  const Properties properties =
      DeviceProperties(message, "/devices/x", "tty", kDevices, {});
  CHECK(Render(properties) ==
        "ACTION=add DEVPATH=/devices/y SUBSYSTEM=input SEQNUM=9");
}

void TestTheExtraPropertiesComeLast() {
  const Properties extra = {{.name = "ID_INPUT", .value = "1"},
                            {.name = "ID_INPUT_KEY", .value = "1"}};
  const Properties properties = DeviceProperties(
      {{.name = "A", .value = "1"}}, "/p", "input", kDevices, extra);
  CHECK(Render(properties) ==
        "A=1 DEVPATH=/p SUBSYSTEM=input ID_INPUT=1 "
        "ID_INPUT_KEY=1");
}

void TestADeviceWithoutDevnameKeepsNoDevnameProperty() {
  const Properties properties = DeviceProperties({{.name = "A", .value = "1"}},
                                                 "/p", "input", kDevices, {});
  CHECK(Render(properties) == "A=1 DEVPATH=/p SUBSYSTEM=input");
}

void TestOnlyTheFirstDevnameBecomesTheDevnode() {
  const Properties uevent = {{.name = "DEVNAME", .value = "a"},
                             {.name = "DEVNAME", .value = "b"}};
  const Properties properties =
      DeviceProperties(uevent, "/p", "s", kDevices, {});
  CHECK(Render(properties) ==
        "DEVNAME=/virtual/devices/a DEVNAME=b DEVPATH=/p SUBSYSTEM=s");
}

void TestTheDevnumIsMadeLikeTheLibcMakedev() {
  CHECK(Devnum({{"MAJOR", "13"}, {"MINOR", "64"}}) == ((13U << 8U) | 64U));
  CHECK(Devnum({{"MAJOR", "1"}, {"MINOR", "256"}}) ==
        ((1U << 8U) | (1U << 20U)));
  CHECK(Devnum({{"MAJOR", "4096"}, {"MINOR", "0"}}) ==
        (static_cast<std::uint64_t>(4096) << 32U));
  CHECK(Devnum({{"MAJOR", "4095"}, {"MINOR", "255"}}) ==
        ((4095U << 8U) | 255U));
}

void TestADevnumNeedsBothNumbers() {
  CHECK(Devnum({{"MAJOR", "13"}}) == 0);
  CHECK(Devnum({{"MINOR", "64"}}) == 0);
  CHECK(Devnum({}) == 0);
}

void TestAnUnreadableNumberGivesNoDevnum() {
  CHECK(Devnum({{"MAJOR", "13x"}, {"MINOR", "64"}}) == 0);
  CHECK(Devnum({{"MAJOR", "13"}, {"MINOR", ""}}) == 0);
  CHECK(Devnum({{"MAJOR", "-1"}, {"MINOR", "64"}}) == 0);
}

void TestSplitDevnumReturnsTheMajorAndMinor() {
  const auto small = SplitDevnum(Devnum(
      {{.name = "MAJOR", .value = "13"}, {.name = "MINOR", .value = "64"}}));
  CHECK(small.major == 13);
  CHECK(small.minor == 64);
  const auto large = SplitDevnum(Devnum({{.name = "MAJOR", .value = "4097"},
                                         {.name = "MINOR", .value = "4660"}}));
  CHECK(large.major == 4097);
  CHECK(large.minor == 4660);
  const auto none = SplitDevnum(0);
  CHECK(none.major == 0);
  CHECK(none.minor == 0);
}

}  // namespace

int main() {
  TestTheDevnodeIsTheDeviceRootThenDevname();
  TestADeviceWithoutDevnameHasNoDevnode();
  TestAnEmptyDevnameIsNoDevnode();
  TestThePropertiesAreTheUeventWithTheDevnodeAndTheTwoPaths();
  TestAMessageWithItsOwnPathsKeepsThem();
  TestTheExtraPropertiesComeLast();
  TestADeviceWithoutDevnameKeepsNoDevnameProperty();
  TestOnlyTheFirstDevnameBecomesTheDevnode();
  TestTheDevnumIsMadeLikeTheLibcMakedev();
  TestADevnumNeedsBothNumbers();
  TestAnUnreadableNumberGivesNoDevnum();
  TestSplitDevnumReturnsTheMajorAndMinor();
  return check_status();
}
