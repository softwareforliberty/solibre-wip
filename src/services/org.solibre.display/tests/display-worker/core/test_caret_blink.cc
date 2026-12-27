// Covers: toolkit-demo R28, R46; text-editor R4
//
// The caret's blink: shown first, 500 ms each way from the focus while the
// window has keyboard focus, shown for good 10 seconds after the later of the
// last event and the focus, and the time it next changes.
#include "scene/caret_blink.h"

#include <cstdint>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The numbers are the cases' times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CaretBlink;
using solibre::testing::Expect;

constexpr std::int64_t kMs = 1000;
constexpr std::int64_t kSecond = 1000 * kMs;

void TestTheCaretIsShownThenHiddenEvery500Milliseconds() {
  CaretBlink blink;
  blink.TakeFocus(2 * kSecond);
  Expect(blink.Shown(2 * kSecond, true));
  Expect(blink.Shown(2 * kSecond + 499 * kMs, true));
  Expect(!blink.Shown(2 * kSecond + 500 * kMs, true));
  Expect(blink.Shown(2 * kSecond + 1000 * kMs, true));
}

void TestThereIsNoCaretAndNoDeadlineWithoutKeyboardFocus() {
  CaretBlink blink;
  blink.TakeFocus(0);
  Expect(!blink.Shown(0, false));
  Expect(!blink.NextChange(0, false).has_value());
}

void TestTheNextChangeIsTheNextTimeTheCaretChanges() {
  CaretBlink blink;
  blink.TakeFocus(0);
  Expect(blink.NextChange(0, true) == 500 * kMs);
  Expect(blink.NextChange(500 * kMs, true) == 1000 * kMs);
  Expect(blink.NextChange(700 * kMs, true) == 1000 * kMs);
}

void TestAnEventDoesNotRestartTheTurnButSettlesTenSecondsAfterIt() {
  CaretBlink blink;
  blink.TakeFocus(0);
  blink.Touch(300 * kMs);
  Expect(!blink.Shown(600 * kMs, true));
  Expect(blink.Shown(300 * kMs + 10 * kSecond, true));
  Expect(blink.Shown(300 * kMs + 10 * kSecond + 600 * kMs, true));
  Expect(!blink.NextChange(300 * kMs + 10 * kSecond, true).has_value());
}

void TestTheNextChangeIsTheSettleTimeWhenThatComesFirst() {
  CaretBlink blink;
  blink.TakeFocus(0);
  blink.Touch(9800 * kMs);
  Expect(blink.NextChange(10000 * kMs, true) == 10500 * kMs);
  Expect(blink.NextChange(19700 * kMs, true) == 19800 * kMs);
}

void TestAnEarlierEventNeverMovesTheSettleTimeBack() {
  CaretBlink blink;
  blink.TakeFocus(0);
  blink.Touch(5 * kSecond);
  blink.Touch(2 * kSecond);
  Expect(!blink.NextChange(15 * kSecond, true).has_value());
  Expect(blink.NextChange(14600 * kMs, true) == 15 * kSecond);
}

void TestTakingTheFocusAgainRestartsTheTurnAndTheTenSeconds() {
  CaretBlink blink;
  blink.TakeFocus(0);
  blink.TakeFocus(20 * kSecond);
  Expect(blink.Shown(20 * kSecond, true));
  Expect(!blink.Shown(20 * kSecond + 600 * kMs, true));
  Expect(blink.NextChange(20 * kSecond + 700 * kMs, true) ==
         20 * kSecond + 1000 * kMs);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheCaretIsShownThenHiddenEvery500Milliseconds();
  TestThereIsNoCaretAndNoDeadlineWithoutKeyboardFocus();
  TestTheNextChangeIsTheNextTimeTheCaretChanges();
  TestAnEventDoesNotRestartTheTurnButSettlesTenSecondsAfterIt();
  TestTheNextChangeIsTheSettleTimeWhenThatComesFirst();
  TestAnEarlierEventNeverMovesTheSettleTimeBack();
  TestTakingTheFocusAgainRestartsTheTurnAndTheTenSeconds();
  return check_status();
}
