// Covers: gui-toolchain R20, R24
//
// Parsing a uevent file, and accepting or dropping a kernel datagram.
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "core/ports.h"
#include "core/uevent.h"

namespace {

using solibre::udev::AcceptUevent;
using solibre::udev::Datagram;
using solibre::udev::FindProperty;
using solibre::udev::ParseUeventFile;

// The kernel's port id, and any other.
constexpr std::uint32_t kKernel = 0;
constexpr std::uint32_t kOther = 7;

// A kernel message: a summary line, then NUL-ended KEY=value pairs.
const std::string kMessage =
    std::string("add@/devices/x", 14) + '\0' + std::string("ACTION=add") +
    '\0' + std::string("DEVPATH=/devices/x") + '\0' +
    std::string("SUBSYSTEM=input") + '\0' + std::string("SEQNUM=9") + '\0';

// A message holding only the given pairs.
std::string Message(std::initializer_list<std::string_view> pairs) {
  std::string message;
  for (const std::string_view pair : pairs) {
    message.append(pair);
    message.push_back('\0');
  }
  return message;
}

Datagram FromKernel(const std::string &bytes) {
  return Datagram{.bytes = bytes, .sender = kKernel, .truncated = false};
}

void TestFileKeepsPairsInOrder() {
  const auto properties = ParseUeventFile("MAJOR=13\nMINOR=64\nDEVNAME=x\n");
  CHECK(properties.size() == 3);
  CHECK(properties[0].name == "MAJOR" && properties[0].value == "13");
  CHECK(properties[1].name == "MINOR" && properties[1].value == "64");
  CHECK(properties[2].name == "DEVNAME" && properties[2].value == "x");
}

void TestFileSplitsAtTheFirstEquals() {
  const auto properties = ParseUeventFile("A=two=2\nB=\n");
  CHECK(properties.size() == 2);
  CHECK(properties[0].value == "two=2");
  CHECK(properties[1].name == "B" && properties[1].value.empty());
}

void TestFileIgnoresLinesWithoutAKey() {
  const auto properties = ParseUeventFile("bad\n=x\n\nA=1\n");
  CHECK(properties.size() == 1);
  CHECK(properties[0].name == "A");
}

void TestFileReadsALastLineWithNoNewline() {
  const auto properties = ParseUeventFile("A=1\nB=2");
  CHECK(properties.size() == 2);
  CHECK(properties[1].value == "2");
}

void TestEmptyFileHasNoProperties() { CHECK(ParseUeventFile("").empty()); }

void TestFindGivesTheFirstOfADuplicate() {
  const auto properties = ParseUeventFile("A=1\nB=2\nA=3\n");
  const auto found = FindProperty(properties, "A");
  CHECK(found.has_value());
  if (found.has_value()) {
    CHECK(*found == "1");
  }
  CHECK(!FindProperty(properties, "C").has_value());
}

void TestKernelMessageIsAccepted() {
  const auto event = AcceptUevent(FromKernel(kMessage));
  CHECK(event.has_value());
  if (!event.has_value()) {
    return;
  }
  CHECK(event->action == "add");
  CHECK(event->devpath == "/devices/x");
  CHECK(event->subsystem == "input");
}

void TestAcceptedMessageKeepsItsPairsInOrder() {
  const auto event = AcceptUevent(FromKernel(kMessage));
  CHECK(event.has_value());
  if (!event.has_value()) {
    return;
  }
  CHECK(event->properties.size() == 4);
  CHECK(event->properties[0].name == "ACTION");
  CHECK(event->properties[3].name == "SEQNUM");
  CHECK(event->properties[3].value == "9");
}

void TestMessageFromAnotherSenderIsDropped() {
  CHECK(!AcceptUevent(
             Datagram{.bytes = kMessage, .sender = kOther, .truncated = false})
             .has_value());
}

void TestTruncatedMessageIsDropped() {
  CHECK(!AcceptUevent(
             Datagram{.bytes = kMessage, .sender = kKernel, .truncated = true})
             .has_value());
}

void TestMessageMissingAPairIsDropped() {
  const std::string no_action =
      Message({"DEVPATH=/devices/x", "SUBSYSTEM=input"});
  const std::string no_devpath = Message({"ACTION=add", "SUBSYSTEM=input"});
  const std::string no_subsystem =
      Message({"ACTION=add", "DEVPATH=/devices/x"});
  CHECK(!AcceptUevent(FromKernel(no_action)).has_value());
  CHECK(!AcceptUevent(FromKernel(no_devpath)).has_value());
  CHECK(!AcceptUevent(FromKernel(no_subsystem)).has_value());
}

void TestMessageWithAnEmptyPairIsDropped() {
  const std::string empty_action =
      Message({"ACTION=", "DEVPATH=/devices/x", "SUBSYSTEM=input"});
  CHECK(!AcceptUevent(FromKernel(empty_action)).has_value());
}

void TestEmptyMessageIsDropped() {
  CHECK(!AcceptUevent(FromKernel("")).has_value());
}

}  // namespace

int main() {
  TestFileKeepsPairsInOrder();
  TestFileSplitsAtTheFirstEquals();
  TestFileIgnoresLinesWithoutAKey();
  TestFileReadsALastLineWithNoNewline();
  TestEmptyFileHasNoProperties();
  TestFindGivesTheFirstOfADuplicate();
  TestKernelMessageIsAccepted();
  TestAcceptedMessageKeepsItsPairsInOrder();
  TestMessageFromAnotherSenderIsDropped();
  TestTruncatedMessageIsDropped();
  TestMessageMissingAPairIsDropped();
  TestMessageWithAnEmptyPairIsDropped();
  TestEmptyMessageIsDropped();
  return check_status();
}
