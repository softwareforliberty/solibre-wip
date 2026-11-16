// Covers: scene-workers R43
//
// The window record's lines, in device pixels with the title escaped, and
// the time it is next written.
#include "core/window_record.h"

#include <cstdint>
#include <optional>
#include <string>

#include "../../../support/check.h"
#include "../../expect.h"
#include "core/windows.h"

// The places, sizes and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::WindowKey;
using solibre::display::WindowRecord;
using solibre::display::WindowStack;
using solibre::display::WorkerId;
using solibre::display::testing::Expect;

std::int32_t PidOf(WorkerId worker) {
  return worker == 0 ? 0 : static_cast<std::int32_t>(worker) + 100;
}

void TestOneLineForEachWindowBottomToTopWithThePidAndFocus() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{1, 1}, "one", 200, 100)->worker = 3;
  stack.Place(WindowKey{1, 2}, "two", 100, 80)->worker = 4;
  const std::string text = WindowRecord::Text(stack, PidOf, 1.0);
  Expect(text ==
         "103 1 40 72 200 100 0 ok one\n"
         "104 2 72 104 100 80 1 ok two\n");
}

void TestTheNumbersAreInDevicePixelsRoundedHalvesUp() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{1, 1}, "t", 101, 81)->worker = 1;
  // 40 * 1.5, 72 * 1.5, 101 * 1.5 = 151.5 and 81 * 1.5 = 121.5.
  Expect(WindowRecord::Text(stack, PidOf, 1.5) ==
         "101 1 60 108 152 122 1 ok t\n");
}

void TestAWindowWithNoWorkerHasPidZeroAndAnUnresponsiveOneSaysSo() {
  WindowStack stack(1000, 800);
  auto *window = stack.Place(WindowKey{1, 1}, "t", 200, 100);
  window->unresponsive = true;
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "0 1 40 72 200 100 1 unresponsive t\n");
  stack.Focus(std::nullopt);
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "0 1 40 72 200 100 0 unresponsive t\n");
}

void TestControlBytesInATitleAreEscaped() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{1, 1}, std::string("a\x1b[2J\n\x7f\xC3\xA9", 9), 200,
              100);
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "0 1 40 72 200 100 1 ok a\\x1b[2J\\x0a\\x7f\xC3\xA9\n");
}

void TestASpaceInATitleIsKept() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{1, 1}, "a b", 200, 100);
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "0 1 40 72 200 100 1 ok a b\n");
}

void TestNoWindowsMakeAnEmptyRecord() {
  const WindowStack stack(1000, 800);
  Expect(WindowRecord::Text(stack, PidOf, 1.0).empty());
}

void TestNothingIsWrittenUntilAChangeAndTheFirstWriteIsAtOnce() {
  WindowRecord record;
  Expect(!record.NextWrite(50).has_value());
  record.Changed();
  Expect(record.NextWrite(50) == 50);
}

void TestALaterWriteWaitsASecondFromTheLastAttemptAndAChangeDoesNotPushItBack() {
  WindowRecord record;
  record.Changed();
  record.Attempted(100, true);
  Expect(!record.NextWrite(200).has_value());
  record.Changed();
  Expect(record.NextWrite(200) == 1100);
  record.Changed();
  Expect(record.NextWrite(900) == 1100);
  Expect(record.NextWrite(5000) == 5000);
}

void TestAFailedWriteLeavesTheChangeWaiting() {
  WindowRecord record;
  record.Changed();
  record.Attempted(0, false);
  Expect(record.NextWrite(10) == 1000);
  record.Attempted(1000, true);
  Expect(!record.NextWrite(1001).has_value());
}

void TestEachFailedWriteWaitsASecondFromItself() {
  WindowRecord record;
  record.Changed();
  record.Attempted(0, false);
  record.Attempted(1000, false);
  Expect(record.NextWrite(1001) == 2000);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOneLineForEachWindowBottomToTopWithThePidAndFocus();
  TestTheNumbersAreInDevicePixelsRoundedHalvesUp();
  TestAWindowWithNoWorkerHasPidZeroAndAnUnresponsiveOneSaysSo();
  TestControlBytesInATitleAreEscaped();
  TestASpaceInATitleIsKept();
  TestNoWindowsMakeAnEmptyRecord();
  TestNothingIsWrittenUntilAChangeAndTheFirstWriteIsAtOnce();
  TestALaterWriteWaitsASecondFromTheLastAttemptAndAChangeDoesNotPushItBack();
  TestAFailedWriteLeavesTheChangeWaiting();
  TestEachFailedWriteWaitsASecondFromItself();
  return check_status();
}
