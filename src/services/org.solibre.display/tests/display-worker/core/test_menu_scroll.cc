// Covers: file-tracking R43
//
// How a menu taller than its room scrolls: the room, the arrow rows, the 50 ms
// steps and the wheel's moves.
#include "core/menu_scroll.h"

#include <cstdint>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::MenuScroll;
using solibre::testing::Expect;
using Arrow = MenuScroll::Arrow;

constexpr std::int64_t kMs = 1000;

// Takes each step when it is due, until none is.
void StepWhileDue(MenuScroll &menu) {
  std::int64_t now = 0;
  for (auto due = menu.NextDeadline(); due.has_value() && now < 5000 * kMs;
       due = menu.NextDeadline()) {
    now = *due;
    Expect(menu.Step(now));
  }
}

void TestAMenuThatFitsIsAsHighAsItsContent() {
  const MenuScroll menu(100, 300);
  Expect(menu.Height() == 100);
  Expect(!menu.ArrowAbove());
  Expect(!menu.ArrowBelow());
}

void TestATallMenuIsAsHighAsItsRoomWithAnArrowRowBelow() {
  const MenuScroll menu(1000, 300);
  Expect(menu.Height() == 300);
  Expect(menu.Offset() == 0);
  Expect(!menu.ArrowAbove());
  Expect(menu.ArrowBelow());
}

void TestTheWheelMovesTheItemsByItsAmount() {
  MenuScroll menu(1000, 300);
  menu.Wheel(50);
  Expect(menu.Offset() == 50);
  Expect(menu.ArrowAbove());
  Expect(menu.ArrowBelow());
}

void TestTheWheelStaysWithinTheMenusEnds() {
  MenuScroll menu(1000, 300);
  menu.Wheel(-20);
  Expect(menu.Offset() == 0);
  menu.Wheel(5000);
  // The last item shows whole under the `▲` row, with no `▼` row below it.
  Expect(menu.Offset() == 1000 - 300 + 24);
  Expect(menu.ArrowAbove());
  Expect(!menu.ArrowBelow());
  menu.Wheel(-5000);
  Expect(menu.Offset() == 0);
  Expect(!menu.ArrowAbove());
}

void TestRestingOnAnArrowStepsAnItemEvery50Milliseconds() {
  MenuScroll menu(1000, 300);
  menu.Rest(Arrow::kBelow, 1000 * kMs);
  Expect(menu.NextDeadline() == 1050 * kMs);
  Expect(!menu.Step(1049 * kMs));
  Expect(menu.Offset() == 0);
  Expect(menu.Step(1050 * kMs));
  Expect(menu.Offset() == 24);
  Expect(menu.NextDeadline() == 1100 * kMs);
}

void TestTheStepsStopWhereTheLastItemShowsWhole() {
  MenuScroll menu(1000, 300);
  menu.Rest(Arrow::kBelow, 0);
  StepWhileDue(menu);
  Expect(menu.Offset() == 1000 - 300 + 24);
  Expect(!menu.ArrowBelow());
  Expect(menu.ArrowAbove());
  Expect(!menu.NextDeadline().has_value());
}

void TestStepsUpStopAtTheTopAndLeavingTheArrowStopsThem() {
  MenuScroll menu(1000, 300);
  menu.Wheel(5000);
  menu.Rest(Arrow::kAbove, 0);
  StepWhileDue(menu);
  Expect(menu.Offset() == 0);
  Expect(!menu.ArrowAbove());
  menu.Rest(Arrow::kBelow, 6000 * kMs);
  menu.Rest(Arrow::kNone, 6010 * kMs);
  Expect(!menu.NextDeadline().has_value());
  Expect(!menu.Step(6100 * kMs));
}

void TestAMenuThatBarelyFitsNeverScrolls() {
  MenuScroll menu(290, 300);
  menu.Wheel(50);
  Expect(menu.Offset() == 0);
  menu.Rest(Arrow::kBelow, 0);
  Expect(!menu.NextDeadline().has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAMenuThatFitsIsAsHighAsItsContent();
  TestATallMenuIsAsHighAsItsRoomWithAnArrowRowBelow();
  TestTheWheelMovesTheItemsByItsAmount();
  TestTheWheelStaysWithinTheMenusEnds();
  TestRestingOnAnArrowStepsAnItemEvery50Milliseconds();
  TestTheStepsStopWhereTheLastItemShowsWhole();
  TestStepsUpStopAtTheTopAndLeavingTheArrowStopsThem();
  TestAMenuThatBarelyFitsNeverScrolls();
  return check_status();
}
