// Covers: desktop R36, R37
//
// The places of the bar's and the dock's windows, in screen units.
#include "core/dock_model.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are screen sizes and the dock's measures in screen units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::desktop::BarBox;
using solibre::desktop::Box;
using solibre::desktop::DockBox;
using solibre::testing::Expect;

void TestTheBarFillsTheTopBandOfTheScreenAt28High() {
  Expect(BarBox(1280) == Box(0, 0, 1280, 28));
  Expect(BarBox(640) == Box(0, 0, 640, 28));
}

void TestTheDockIsCentredAlongTheBottomFourAboveItsEdge() {
  // One tile: 8 + 56 wide, 64 high, 4 above the bottom.
  Expect(DockBox(1, 1280, 800) == Box(608, 732, 64, 64));
}

void TestTheDocksWidthIs8Plus56nPlus4TimesNMinus1() {
  Expect(DockBox(2, 1280, 800).width == 8 + 112 + 4);
  Expect(DockBox(3, 1280, 800).width == 8 + 168 + 8);
  Expect(DockBox(16, 1280, 800).width == 8 + 896 + 60);
}

void TestTheDockStaysCentredAsItGrowsAndAtAnotherScreenSize() {
  const Box three = DockBox(3, 1280, 800);
  Expect(three.x == (1280 - three.width) / 2);
  Expect(three.y == 800 - 4 - 64);
  const Box other = DockBox(3, 1024, 600);
  Expect(other.x == (1024 - three.width) / 2);
  Expect(other.y == 600 - 4 - 64);
  Expect(other.height == 64);
}

void TestNoTilesGiveNoDock() { Expect(DockBox(0, 1280, 800) == Box()); }

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheBarFillsTheTopBandOfTheScreenAt28High();
  TestTheDockIsCentredAlongTheBottomFourAboveItsEdge();
  TestTheDocksWidthIs8Plus56nPlus4TimesNMinus1();
  TestTheDockStaysCentredAsItGrowsAndAtAnotherScreenSize();
  TestNoTilesGiveNoDock();
  return check_status();
}
