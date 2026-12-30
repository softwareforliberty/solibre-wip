// Covers: spreadsheet R13, R16, R34
//
// The grid's geometry: a cell's box, what a point is over, column names.
#include "scene/grid_geometry.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the spec's Toolkit API default look.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using scene::CellAt;
using scene::CellBox;
using scene::CellPos;
using scene::ColumnName;
using scene::GridHit;
using solibre::testing::Expect;

void TestTheDefaultLookIs100By24WithHeaders() {
  Expect(scene::kGridColumnWidth == 100);
  Expect(scene::kGridRowHeight == 24);
  Expect(scene::kGridRowHeaderWidth == 48);
  Expect(scene::kGridColumnHeaderHeight == 24);
}

void TestACellsBoxIsBelowAndRightOfTheHeaders() {
  const auto first = CellBox({.row = 0, .column = 0});
  Expect(first.x == 48 && first.y == 24);
  Expect(first.width == 100 && first.height == 24);
  const auto last = CellBox({.row = 999, .column = 25});
  Expect(last.x == 48 + 25 * 100 && last.y == 24 + 999 * 24);
}

void TestAPointIsOverACellAHeaderOrNothing() {
  const auto cell = CellAt(60, 30, 0, 0, 1000, 26);
  Expect(cell.kind == GridHit::Kind::kCell &&
         cell.cell == CellPos{.row = 0, .column = 0});
  Expect(CellAt(10, 30, 0, 0, 1000, 26).kind == GridHit::Kind::kHeader);
  Expect(CellAt(60, 10, 0, 0, 1000, 26).kind == GridHit::Kind::kHeader);
  Expect(CellAt(10, 10, 0, 0, 1000, 26).kind == GridHit::Kind::kHeader);
  Expect(CellAt(-1, 30, 0, 0, 1000, 26).kind == GridHit::Kind::kNone);
  Expect(CellAt(60, -1, 0, 0, 1000, 26).kind == GridHit::Kind::kNone);
}

void TestTheEdgesOfACellBelongToTheNextCell() {
  Expect(CellAt(48, 24, 0, 0, 1000, 26).cell == CellPos{.row = 0, .column = 0});
  Expect(CellAt(147.5, 47.5, 0, 0, 1000, 26).cell ==
         CellPos{.row = 0, .column = 0});
  Expect(CellAt(148, 48, 0, 0, 1000, 26).cell ==
         CellPos{.row = 1, .column = 1});
}

void TestScrollingMovesTheCellsUnderThePoint() {
  // Scrolled by 250 across and 100 down: (60, 30) is 262 and 106 into the
  // cells.
  const auto hit = CellAt(60, 30, 250, 100, 1000, 26);
  Expect(hit.kind == GridHit::Kind::kCell &&
         hit.cell == CellPos{.row = 4, .column = 2});
  // The headers stay where they are.
  Expect(CellAt(10, 30, 250, 100, 1000, 26).kind == GridHit::Kind::kHeader);
}

void TestAPointPastTheSheetIsOverNothing() {
  Expect(CellAt(48 + 2600, 30, 0, 0, 1000, 26).kind == GridHit::Kind::kNone);
  Expect(CellAt(48 + 2599, 30, 0, 0, 1000, 26).cell ==
         CellPos{.row = 0, .column = 25});
  Expect(CellAt(60, 24 + 24 * 1000, 0, 0, 1000, 26).kind ==
         GridHit::Kind::kNone);
  Expect(CellAt(60, 24 + 24 * 1000 - 1, 0, 0, 1000, 26).cell ==
         CellPos{.row = 999, .column = 0});
}

void TestColumnNamesGoAToZThenAA() {
  Expect(ColumnName(0) == "A");
  Expect(ColumnName(25) == "Z");
  Expect(ColumnName(26) == "AA");
  Expect(ColumnName(27) == "AB");
  Expect(ColumnName(51) == "AZ");
  Expect(ColumnName(52) == "BA");
  Expect(ColumnName(701) == "ZZ");
  Expect(ColumnName(702) == "AAA");
  Expect(ColumnName(1023) == "AMJ");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheDefaultLookIs100By24WithHeaders();
  TestACellsBoxIsBelowAndRightOfTheHeaders();
  TestAPointIsOverACellAHeaderOrNothing();
  TestTheEdgesOfACellBelongToTheNextCell();
  TestScrollingMovesTheCellsUnderThePoint();
  TestAPointPastTheSheetIsOverNothing();
  TestColumnNamesGoAToZThenAA();
  return check_status();
}
