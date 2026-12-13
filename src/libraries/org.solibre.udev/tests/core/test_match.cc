// Covers: gui-toolchain R22, R23
//
// The filters of an enumeration and of a monitor, and the subsystem-and-devtype
// test that a parent lookup shares with the monitor's.
#include <optional>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "core/match.h"

namespace {

using solibre::udev::DeviceFilter;
using solibre::udev::MatchesSubsystemAndDevtype;
using solibre::udev::MonitorFilter;

void TestAnEmptyDeviceFilterMatchesEveryDevice() {
  const DeviceFilter filter;
  CHECK(filter.Matches("input", "event1"));
  CHECK(filter.Matches("", ""));
}

void TestADeviceMatchesAnySubsystemAdded() {
  DeviceFilter filter;
  filter.AddSubsystem("input");
  filter.AddSubsystem("tty");
  CHECK(filter.Matches("input", "x"));
  CHECK(filter.Matches("tty", "x"));
  CHECK(!filter.Matches("block", "x"));
}

void TestASubsystemMatchIsExactNotAPattern() {
  DeviceFilter filter;
  filter.AddSubsystem("in*");
  CHECK(!filter.Matches("input", "x"));
  CHECK(filter.Matches("in*", "x"));
  DeviceFilter prefix;
  prefix.AddSubsystem("input");
  CHECK(!prefix.Matches("inpu", "x"));
  CHECK(!prefix.Matches("input2", "x"));
}

void TestASysnameIsMatchedAsAnFnmatchPattern() {
  DeviceFilter filter;
  filter.AddSysname("event*");
  CHECK(filter.Matches("input", "event1"));
  CHECK(filter.Matches("input", "event"));
  CHECK(!filter.Matches("input", "mouse0"));
  CHECK(!filter.Matches("input", "xevent1"));
}

void TestASysnamePatternTakesQuestionMarksAndBrackets() {
  DeviceFilter filter;
  filter.AddSysname("event?");
  filter.AddSysname("js[0-3]");
  CHECK(filter.Matches("input", "event1"));
  CHECK(!filter.Matches("input", "event12"));
  CHECK(filter.Matches("input", "js2"));
  CHECK(!filter.Matches("input", "js4"));
}

void TestADeviceMatchesAnySysnameAdded() {
  DeviceFilter filter;
  filter.AddSysname("a*");
  filter.AddSysname("b*");
  CHECK(filter.Matches("x", "alpha"));
  CHECK(filter.Matches("x", "beta"));
  CHECK(!filter.Matches("x", "gamma"));
}

void TestADeviceMustMatchEachKindAdded() {
  DeviceFilter filter;
  filter.AddSubsystem("input");
  filter.AddSysname("event*");
  CHECK(filter.Matches("input", "event1"));
  CHECK(!filter.Matches("tty", "event1"));
  CHECK(!filter.Matches("input", "mouse0"));
}

void TestOnlyASysnameLeavesEverySubsystemMatching() {
  DeviceFilter filter;
  filter.AddSysname("event*");
  CHECK(filter.Matches("anything", "event1"));
}

void TestAnEmptyMonitorFilterPassesEveryEvent() {
  const MonitorFilter filter;
  CHECK(filter.Matches("input", "usb_device"));
  CHECK(filter.Matches("input", ""));
}

void TestAMonitorMatchIsASubsystemAndADevtype() {
  MonitorFilter filter;
  filter.Add("usb", "usb_device");
  CHECK(filter.Matches("usb", "usb_device"));
  CHECK(!filter.Matches("usb", "usb_interface"));
  CHECK(!filter.Matches("input", "usb_device"));
}

void TestAMissingDevtypeMatchesAny() {
  MonitorFilter filter;
  filter.Add("input", std::nullopt);
  CHECK(filter.Matches("input", "anything"));
  CHECK(filter.Matches("input", ""));
  CHECK(!filter.Matches("tty", "anything"));
}

void TestAnEmptyDevtypeIsNotAMissingOne() {
  MonitorFilter filter;
  filter.Add("input", std::string());
  CHECK(filter.Matches("input", ""));
  CHECK(!filter.Matches("input", "anything"));
}

void TestAMonitorEventMatchesAnyMatchAdded() {
  MonitorFilter filter;
  filter.Add("usb", "usb_device");
  filter.Add("input", std::nullopt);
  CHECK(filter.Matches("usb", "usb_device"));
  CHECK(filter.Matches("input", "x"));
  CHECK(!filter.Matches("usb", "x"));
}

void TestTheSharedTestNeedsTheSubsystem() {
  CHECK(MatchesSubsystemAndDevtype("input", "", "input", std::nullopt));
  CHECK(!MatchesSubsystemAndDevtype("tty", "", "input", std::nullopt));
  CHECK(!MatchesSubsystemAndDevtype("tty", "", "input", "x"));
}

void TestTheSharedTestComparesADevtypeOnlyWhenGiven() {
  CHECK(MatchesSubsystemAndDevtype("usb", "usb_device", "usb", "usb_device"));
  CHECK(!MatchesSubsystemAndDevtype("usb", "usb_device", "usb", "other"));
  CHECK(MatchesSubsystemAndDevtype("usb", "usb_device", "usb", std::nullopt));
  CHECK(MatchesSubsystemAndDevtype("usb", "", "usb", std::string_view()));
  CHECK(!MatchesSubsystemAndDevtype("usb", "x", "usb", std::string_view()));
}

}  // namespace

int main() {
  TestAnEmptyDeviceFilterMatchesEveryDevice();
  TestADeviceMatchesAnySubsystemAdded();
  TestASubsystemMatchIsExactNotAPattern();
  TestASysnameIsMatchedAsAnFnmatchPattern();
  TestASysnamePatternTakesQuestionMarksAndBrackets();
  TestADeviceMatchesAnySysnameAdded();
  TestADeviceMustMatchEachKindAdded();
  TestOnlyASysnameLeavesEverySubsystemMatching();
  TestAnEmptyMonitorFilterPassesEveryEvent();
  TestAMonitorMatchIsASubsystemAndADevtype();
  TestAMissingDevtypeMatchesAny();
  TestAnEmptyDevtypeIsNotAMissingOne();
  TestAMonitorEventMatchesAnyMatchAdded();
  TestTheSharedTestNeedsTheSubsystem();
  TestTheSharedTestComparesADevtypeOnlyWhenGiven();
  return check_status();
}
