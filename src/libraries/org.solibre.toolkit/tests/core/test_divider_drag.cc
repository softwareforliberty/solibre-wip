// Covers: controls-state-in-app-part-1 R14
//
// The width a drag of a divider gives the sidebar pane.
#include "core/divider_drag.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::DividerDrag;

// A pane at 200 of 160 to 320, pressed at 2 across, with the pointer `right`
// of the press.
int WidthAfter(double right) {
  return DividerDrag(2, 200).WidthAt(2 + right, 160, 320);
}

void TestAMoveAddsTheDistanceFromThePressToTheWidth() {
  Expect(WidthAfter(50) == 250);
  Expect(WidthAfter(-30) == 170);
}

void TestTheWidthStaysWithinTheLimitsAndReturnsFromThem() {
  Expect(WidthAfter(500) == 320);
  Expect(WidthAfter(-500) == 160);
  Expect(WidthAfter(10) == 210);
}

// A half unit goes up, as the width is rounded once it is held within the
// limits.
void TestAPartOfAUnitRoundsToTheNearestWholeUnit() {
  Expect(WidthAfter(2.25) == 202);
  Expect(WidthAfter(2.5) == 203);
  Expect(WidthAfter(-2.25) == 198);
  Expect(WidthAfter(-2.75) == 197);
}

void TestLimitsThatChangeDuringADragHoldTheNextMove() {
  const DividerDrag drag(0, 200);
  Expect(drag.WidthAt(50, 160, 220) == 220);
  Expect(drag.WidthAt(50, 300, 400) == 300);
  Expect(drag.WidthAt(50, 160, 320) == 250);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPartOfAUnitRoundsToTheNearestWholeUnit();
  TestLimitsThatChangeDuringADragHoldTheNextMove();
  TestTheWidthStaysWithinTheLimitsAndReturnsFromThem();
  TestAMoveAddsTheDistanceFromThePressToTheWidth();
  return check_status();
}
