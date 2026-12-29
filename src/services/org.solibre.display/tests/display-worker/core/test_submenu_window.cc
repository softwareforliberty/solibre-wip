// Covers: file-tracking R36
//
// Where a submenu opens: at its menu's right edge, level with its item, or at
// the left edge with no room at the right, and moved up to stay on screen.
#include "core/submenu_window.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::PlaceSubmenu;
using solibre::display::SubmenuBox;
using solibre::testing::Expect;

constexpr SubmenuBox kScreen{0, 0, 1280, 800};

void TestTheSubmenuOpensAtTheMenusRightEdgeLevelWithItsItem() {
  const SubmenuBox menu{100, 28, 200, 150};
  const SubmenuBox placed = PlaceSubmenu(menu, 33, {0, 0, 120, 60}, kScreen);
  Expect(placed.x == 300);
  Expect(placed.y == 28 + 33);
  Expect(placed.width == 120 && placed.height == 60);
}

void TestWithNoRoomAtTheRightTheSubmenuOpensAtTheMenusLeftEdge() {
  const SubmenuBox menu{1100, 28, 150, 150};
  const SubmenuBox placed = PlaceSubmenu(menu, 5, {0, 0, 120, 60}, kScreen);
  Expect(placed.x == 1100 - 120);
  Expect(placed.y == 33);
}

void TestTheSubmenuMovesUpToStayOnTheScreen() {
  const SubmenuBox menu{100, 600, 200, 190};
  const SubmenuBox placed = PlaceSubmenu(menu, 150, {0, 0, 120, 100}, kScreen);
  Expect(placed.y == 800 - 100);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSubmenuOpensAtTheMenusRightEdgeLevelWithItsItem();
  TestWithNoRoomAtTheRightTheSubmenuOpensAtTheMenusLeftEdge();
  TestTheSubmenuMovesUpToStayOnTheScreen();
  return check_status();
}
