// Covers: scene-workers R43, steadier-speed-checks R20
//
// The window record's lines, in device pixels with the title escaped, and
// the time it is next written.
#include "core/window_record.h"

#include <cstdint>
#include <optional>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/windows.h"
#include "drawing/geometry.h"

// The places, sizes and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::WindowKey;
using solibre::display::WindowRecord;
using solibre::display::WindowStack;
using solibre::display::WorkerId;
using solibre::testing::Expect;

std::int32_t PidOf(const solibre::display::Window &window) {
  return window.worker == 0 ? 0
                            : static_cast<std::int32_t>(window.worker) + 100;
}

void TestOneLineForEachWindowBottomToTopWithThePidAndFocus() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{.app = 1, .id = 1}, "one", 200, 100)->worker = 3;
  stack.Place(WindowKey{.app = 1, .id = 2}, "two", 100, 80)->worker = 4;
  const std::string text = WindowRecord::Text(stack, PidOf, 1.0);
  Expect(text ==
         "103 1 40 72 200 100 0 ok 0 0 one\n"
         "104 2 72 104 100 80 1 ok 0 0 two\n");
}

// Covers: toolkit-parts R71
void TestAPanelWindowIsInTheRecordOnlyWhileItsAppIsTheFocusedApp() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{.app = 1, .id = 1}, "one", 200, 100)->worker = 3;
  stack.Place(WindowKey{.app = 1, .id = 2}, "panel", 100, 80, std::nullopt,
              solibre::display::WindowKind::kPanel);
  stack.SetFocusedApp(2);
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "103 1 40 72 200 100 1 ok 0 0 one\n");
  stack.SetFocusedApp(1);
  const std::string shown = WindowRecord::Text(stack, PidOf, 1.0);
  Expect(shown.contains("panel"));
}

void TestTheNumbersAreInDevicePixelsRoundedHalvesUp() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{.app = 1, .id = 1}, "t", 101, 81)->worker = 1;
  // 40 * 1.5, 72 * 1.5, 101 * 1.5 = 151.5 and 81 * 1.5 = 121.5.
  Expect(WindowRecord::Text(stack, PidOf, 1.5) ==
         "101 1 60 108 152 122 1 ok 0 0 t\n");
}

void TestAWindowWithNoWorkerHasPidZeroAndAnUnresponsiveOneSaysSo() {
  WindowStack stack(1000, 800);
  auto *window = stack.Place(WindowKey{.app = 1, .id = 1}, "t", 200, 100);
  window->unresponsive = true;
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "0 1 40 72 200 100 1 unresponsive 0 0 t\n");
  stack.Focus(std::nullopt);
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "0 1 40 72 200 100 0 unresponsive 0 0 t\n");
}

// Covers: toolkit-demo R48, Window record: `not-responding` is the state of a
// window whose worker's app is marked, below `unresponsive`.
void TestAMarkedWorkersWindowsSayNotRespondingAndUnresponsiveTakesPrecedence() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{.app = 1, .id = 1}, "one", 200, 100)->worker = 3;
  stack.Place(WindowKey{.app = 1, .id = 2}, "two", 100, 80)->worker = 4;
  const auto marked = [](const solibre::display::Window &window) {
    return window.worker == 3;
  };
  Expect(WindowRecord::Text(stack, PidOf, 1.0, marked) ==
         "103 1 40 72 200 100 0 not-responding 0 0 one\n"
         "104 2 72 104 100 80 1 ok 0 0 two\n");
  stack.Find(WindowKey{.app = 1, .id = 1})->unresponsive = true;
  Expect(WindowRecord::Text(stack, PidOf, 1.0, marked) ==
         "103 1 40 72 200 100 0 unresponsive 0 0 one\n"
         "104 2 72 104 100 80 1 ok 0 0 two\n");
}

// Covers: steadier-speed-checks R20
void TestTheCountsAreZeroByDefaultAndSetValuesShowInOrderBeforeTheTitle() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{.app = 1, .id = 1}, "one", 200, 100)->worker = 3;
  stack.Place(WindowKey{.app = 1, .id = 2}, "two", 100, 80)->worker = 4;
  auto *second = stack.Find(WindowKey{.app = 1, .id = 2});
  second->input_count = 7;
  second->settled_count = 3;
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "103 1 40 72 200 100 0 ok 0 0 one\n"
         "104 2 72 104 100 80 1 ok 7 3 two\n");
}

void TestControlBytesInATitleAreEscaped() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{.app = 1, .id = 1},
              std::string("a\x1b[2J\n\x7f\xC3\xA9", 9), 200, 100);
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "0 1 40 72 200 100 1 ok 0 0 a\\x1b[2J\\x0a\\x7f\xC3\xA9\n");
}

void TestC1ControlsInATitleAreEscapedButOtherTwoByteLettersAreNot() {
  WindowStack stack(1000, 800);
  // U+009B (CSI) and U+009D (OSC) are C1 controls; U+00A0 and U+00E9 are not.
  stack.Place(WindowKey{.app = 1, .id = 1},
              std::string("a\xC2\x9B"
                          "b\xC2\x9D"
                          "c\xC2\x80"
                          "d\xC2\x9F"
                          "e\xC2\xA0"
                          "f\xC3\x9B",
                          18),
              200, 100);
  Expect(
      WindowRecord::Text(stack, PidOf, 1.0) ==
      "0 1 40 72 200 100 1 ok 0 0 a\\xc2\\x9bb\\xc2\\x9dc\\xc2\\x80d\\xc2\\x9f"
      "e\xC2\xA0"
      "f\xC3\x9B\n");
}

void TestASpaceInATitleIsKept() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{.app = 1, .id = 1}, "a b", 200, 100);
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "0 1 40 72 200 100 1 ok 0 0 a b\n");
}

// Covers: desktop R35: the desktop's windows aren't in the record.
void TestTheDesktopsWindowsAreNotInTheRecord() {
  WindowStack stack(1000, 800);
  stack.Place(WindowKey{.app = 1, .id = 1}, "one", 200, 100)->worker = 3;
  stack.PlaceDesktop(
      WindowKey{.app = 2, .id = 1}, solibre::display::WindowKind::kBar, "",
      solibre::display::PixelRect{.x = 0, .y = 0, .width = 1000, .height = 28});
  stack.PlaceDesktop(WindowKey{.app = 2, .id = 2},
                     solibre::display::WindowKind::kMenu, "m",
                     solibre::display::PixelRect{
                         .x = 0, .y = 28, .width = 100, .height = 100});
  // The open menu has the keyboard, not the window under it.
  Expect(WindowRecord::Text(stack, PidOf, 1.0) ==
         "103 1 40 72 200 100 0 ok 0 0 one\n");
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
  TestAPanelWindowIsInTheRecordOnlyWhileItsAppIsTheFocusedApp();
  TestTheNumbersAreInDevicePixelsRoundedHalvesUp();
  TestAWindowWithNoWorkerHasPidZeroAndAnUnresponsiveOneSaysSo();
  TestAMarkedWorkersWindowsSayNotRespondingAndUnresponsiveTakesPrecedence();
  TestTheCountsAreZeroByDefaultAndSetValuesShowInOrderBeforeTheTitle();
  TestControlBytesInATitleAreEscaped();
  TestC1ControlsInATitleAreEscapedButOtherTwoByteLettersAreNot();
  TestASpaceInATitleIsKept();
  TestTheDesktopsWindowsAreNotInTheRecord();
  TestNoWindowsMakeAnEmptyRecord();
  TestNothingIsWrittenUntilAChangeAndTheFirstWriteIsAtOnce();
  TestALaterWriteWaitsASecondFromTheLastAttemptAndAChangeDoesNotPushItBack();
  TestAFailedWriteLeavesTheChangeWaiting();
  TestEachFailedWriteWaitsASecondFromItself();
  return check_status();
}
